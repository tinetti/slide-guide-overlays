use hmac::{Hmac, Mac};
use serde::Deserialize;
use sha2::Sha256;
use std::collections::HashMap;
use std::net::{SocketAddr, UdpSocket};
use std::time::{Duration, Instant};

pub const MAX_PACKET: usize = 1200;
pub const PEER_TTL: Duration = Duration::from_secs(10);

type HmacSha256 = Hmac<Sha256>;

#[derive(Deserialize)]
pub struct Header {
    pub v: u32,
    pub name: String,
    pub seq: u64,
    #[serde(default)]
    pub ts: u64,
}

pub fn sign(key: &[u8], body: &[u8]) -> [u8; 32] {
    let mut m = HmacSha256::new_from_slice(key).expect("hmac accepts any key length");
    m.update(body);
    m.finalize().into_bytes().into()
}

pub fn verify(key: &[u8], pkt: &[u8]) -> Option<Header> {
    if !(33..=MAX_PACKET).contains(&pkt.len()) {
        return None;
    }
    let (tag, body) = pkt.split_at(32);
    let mut m = HmacSha256::new_from_slice(key).ok()?;
    m.update(body);
    m.verify_slice(tag).ok()?;
    let h: Header = serde_json::from_slice(body).ok()?;
    let n = h.name.chars().count();
    (h.v == 1 && (1..=32).contains(&n)).then_some(h)
}

struct Peer {
    addr: SocketAddr,
    last_seen: Instant,
}

pub struct Relay {
    key: Vec<u8>,
    peers: HashMap<Vec<u8>, Peer>,
    last_seq: HashMap<Vec<u8>, u64>, // never expires, so a replay after peer expiry is still rejected
}

impl Relay {
    pub fn new(key: Vec<u8>) -> Self {
        Relay {
            key,
            peers: HashMap::new(),
            last_seq: HashMap::new(),
        }
    }

    pub fn handle(&mut self, sock: &UdpSocket, pkt: &[u8], from: SocketAddr, now: Instant) {
        let Some(h) = verify(&self.key, pkt) else {
            return;
        };
        let name = h.name.as_bytes().to_vec();
        if self.last_seq.get(&name).is_some_and(|&l| h.seq <= l) {
            return;
        }
        self.last_seq.insert(name.clone(), h.seq);
        let peer = Peer {
            addr: from,
            last_seen: now,
        };
        if self.peers.insert(name.clone(), peer).is_none() {
            println!("peer joined: {}", h.name);
        }
        let body =
            serde_json::json!({"v":1,"echo":true,"name":h.name,"seq":h.seq,"ts":h.ts}).to_string();
        let mut echo = sign(&self.key, body.as_bytes()).to_vec();
        echo.extend_from_slice(body.as_bytes());
        let _ = sock.send_to(&echo, from);
        for (n, p) in &self.peers {
            if *n != name {
                let _ = sock.send_to(pkt, p.addr);
            }
        }
    }

    pub fn expire(&mut self, now: Instant) {
        self.peers.retain(|n, p| {
            let live = now.duration_since(p.last_seen) <= PEER_TTL;
            if !live {
                println!("peer expired: {}", String::from_utf8_lossy(n));
            }
            live
        });
    }

    pub fn run(&mut self, sock: &UdpSocket) -> ! {
        sock.set_read_timeout(Some(Duration::from_secs(1)))
            .expect("set_read_timeout");
        let mut buf = [0u8; MAX_PACKET + 1];
        loop {
            if let Ok((n, from)) = sock.recv_from(&mut buf) {
                self.handle(sock, &buf[..n], from, Instant::now());
            }
            self.expire(Instant::now());
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const VECTOR: &str = include_str!("../../testdata/hmac_vector.txt");
    const KEY: &[u8] = b"k";

    fn hex(s: &str) -> Vec<u8> {
        (0..s.len())
            .step_by(2)
            .map(|i| u8::from_str_radix(&s[i..i + 2], 16).unwrap())
            .collect()
    }

    fn field(name: &str) -> Vec<u8> {
        let line = VECTOR
            .lines()
            .find(|l| l.starts_with(&format!("{name}=")))
            .unwrap();
        hex(&line[name.len() + 1..])
    }

    fn pkt(key: &[u8], body: &str) -> Vec<u8> {
        let mut p = sign(key, body.as_bytes()).to_vec();
        p.extend_from_slice(body.as_bytes());
        p
    }

    fn tel(name: &str, seq: u64) -> Vec<u8> {
        pkt(
            KEY,
            &format!(r#"{{"v":1,"name":"{name}","seq":{seq},"ts":77,"vars":{{}}}}"#),
        )
    }

    fn sock() -> UdpSocket {
        let s = UdpSocket::bind("127.0.0.1:0").unwrap();
        s.set_read_timeout(Some(Duration::from_millis(100)))
            .unwrap();
        s
    }

    fn recv(s: &UdpSocket) -> Option<Vec<u8>> {
        let mut b = [0u8; 2048];
        s.recv_from(&mut b).ok().map(|(n, _)| b[..n].to_vec())
    }

    #[test]
    fn hmac_vector() {
        let (key, body) = (field("key"), field("body"));
        assert_eq!(sign(&key, &body).to_vec(), field("mac"));
        let mut p = field("mac");
        p.extend_from_slice(&body);
        let h = verify(&key, &p).unwrap();
        assert_eq!((h.name.as_str(), h.seq, h.ts), ("Jane Doe", 42, 123456789));
    }

    #[test]
    fn hmac_reject() {
        let good = tel("A", 1);
        assert!(verify(KEY, &good).is_some());
        assert!(verify(b"wrong", &good).is_none());
        let mut b = good.clone();
        *b.last_mut().unwrap() ^= 1;
        assert!(verify(KEY, &b).is_none());
        let mut m = good.clone();
        m[0] ^= 1;
        assert!(verify(KEY, &m).is_none());
        assert!(verify(KEY, &good[..32]).is_none());
        let big = format!(
            r#"{{"v":1,"name":"A","seq":1,"pad":"{}"}}"#,
            "x".repeat(1200)
        );
        assert!(verify(KEY, &pkt(KEY, &big)).is_none());
        assert!(verify(KEY, &pkt(KEY, "not json")).is_none());
        assert!(verify(KEY, &pkt(KEY, r#"{"v":2,"name":"A","seq":1}"#)).is_none());
        assert!(verify(KEY, &pkt(KEY, r#"{"v":1,"name":"","seq":1}"#)).is_none());
        let long = format!(r#"{{"v":1,"name":"{}","seq":1}}"#, "n".repeat(33));
        assert!(verify(KEY, &pkt(KEY, &long)).is_none());

        let (relay, a, b) = (sock(), sock(), sock());
        let mut r = Relay::new(KEY.to_vec());
        let now = Instant::now();
        r.handle(&relay, &tel("B", 1), b.local_addr().unwrap(), now);
        recv(&b).unwrap(); // B's echo
        r.handle(
            &relay,
            &pkt(b"wrong", r#"{"v":1,"name":"A","seq":1}"#),
            a.local_addr().unwrap(),
            now,
        );
        assert!(recv(&a).is_none() && recv(&b).is_none());
    }

    #[test]
    fn forward() {
        let (relay, a, b) = (sock(), sock(), sock());
        let mut r = Relay::new(KEY.to_vec());
        let now = Instant::now();
        r.handle(&relay, &tel("B", 1), b.local_addr().unwrap(), now);
        recv(&b).unwrap();
        let p = tel("A", 5);
        r.handle(&relay, &p, a.local_addr().unwrap(), now);
        assert_eq!(recv(&b).unwrap(), p);
        let echo = recv(&a).unwrap();
        assert!(verify(KEY, &echo).is_some());
        let v: serde_json::Value = serde_json::from_slice(&echo[32..]).unwrap();
        assert_eq!(
            v,
            serde_json::json!({"v":1,"echo":true,"name":"A","seq":5,"ts":77})
        );
        assert!(recv(&a).is_none());
    }

    // A shared layout and the answer have no telemetry, and are passed on as they are
    #[test]
    fn forward_layout() {
        let (relay, a, b) = (sock(), sock(), sock());
        let mut r = Relay::new(KEY.to_vec());
        let now = Instant::now();
        let (john, austin) = (a.local_addr().unwrap(), b.local_addr().unwrap());
        r.handle(&relay, &tel("Austin", 1), austin, now);
        recv(&b).unwrap();
        r.handle(&relay, &tel("John", 8), john, now);
        recv(&a).unwrap();
        recv(&b).unwrap();

        let share = |seq: u64| {
            pkt(
                KEY,
                &format!(
                    r#"{{"name":"John","seq":{seq},"share":{{"id":9,"k":[[-40,2.50,800,200,-1,0,-0.25,-0.60,0,20,0.30,0,"A\/J,CD"]],"n":"Race","s":[2560,1440]}},"ts":0,"v":1}}"#
                ),
            )
        };
        r.handle(&relay, &share(9), john, now);
        assert_eq!(recv(&b).unwrap(), share(9));
        recv(&a).unwrap(); // John's echo
        r.handle(&relay, &share(9), john, now); // a repeat needs a new seq
        assert!(recv(&b).is_none());
        r.handle(&relay, &share(10), john, now);
        assert_eq!(recv(&b).unwrap(), share(10));
        recv(&a).unwrap();

        let got = pkt(
            KEY,
            r#"{"got":{"from":"John","id":9},"name":"Austin","seq":2,"ts":0,"v":1}"#,
        );
        r.handle(&relay, &got, austin, now);
        assert_eq!(recv(&a).unwrap(), got);
    }

    #[test]
    fn replay_reject() {
        let (relay, a, b) = (sock(), sock(), sock());
        let mut r = Relay::new(KEY.to_vec());
        let now = Instant::now();
        r.handle(&relay, &tel("B", 1), b.local_addr().unwrap(), now);
        recv(&b).unwrap();
        let from = a.local_addr().unwrap();
        r.handle(&relay, &tel("A", 5), from, now);
        recv(&a).unwrap();
        recv(&b).unwrap();
        r.handle(&relay, &tel("A", 5), from, now);
        r.handle(&relay, &tel("A", 4), from, now);
        assert!(recv(&a).is_none() && recv(&b).is_none());
        r.handle(&relay, &tel("A", 6), from, now);
        assert!(recv(&a).is_some() && recv(&b).is_some());
    }

    #[test]
    fn peer_expiry() {
        let (relay, a, b) = (sock(), sock(), sock());
        let mut r = Relay::new(KEY.to_vec());
        let t0 = Instant::now();
        r.handle(&relay, &tel("B", 9), b.local_addr().unwrap(), t0);
        recv(&b).unwrap();
        let t1 = t0 + Duration::from_secs(11);
        r.expire(t1);
        r.handle(&relay, &tel("A", 1), a.local_addr().unwrap(), t1);
        recv(&a).unwrap();
        assert!(recv(&b).is_none());
        r.handle(&relay, &tel("B", 10), b.local_addr().unwrap(), t1);
        assert!(recv(&b).is_some()); // echo: B rejoins with a higher seq
        assert!(recv(&a).is_some());
    }

    #[test]
    fn replay_after_expiry_rejected() {
        let (relay, a, b) = (sock(), sock(), sock());
        let mut r = Relay::new(KEY.to_vec());
        let t0 = Instant::now();
        r.handle(&relay, &tel("A", 1), a.local_addr().unwrap(), t0);
        recv(&a).unwrap();
        r.handle(&relay, &tel("B", 9), b.local_addr().unwrap(), t0);
        recv(&b).unwrap();
        recv(&a).unwrap();
        let t1 = t0 + Duration::from_secs(11);
        r.expire(t1);
        r.handle(&relay, &tel("A", 2), a.local_addr().unwrap(), t1);
        recv(&a).unwrap();
        r.handle(&relay, &tel("B", 9), b.local_addr().unwrap(), t1); // captured packet replayed
        assert!(recv(&b).is_none() && recv(&a).is_none());
        r.handle(&relay, &tel("B", 1_766_000_000_000), b.local_addr().unwrap(), t1); // restart: wall-clock seq
        assert!(recv(&b).is_some() && recv(&a).is_some());
    }
}
