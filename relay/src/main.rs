use std::net::UdpSocket;
use std::process::exit;

fn main() {
    let key = std::env::var("TEAM_KEY").unwrap_or_default();
    if key.is_empty() {
        eprintln!("TEAM_KEY is missing or empty");
        exit(1);
    }
    let bind = std::env::var("BIND").unwrap_or_else(|_| "0.0.0.0:47800".into());
    let sock = UdpSocket::bind(&bind).unwrap_or_else(|e| {
        eprintln!("bind {bind} failed: {e}");
        exit(1);
    });
    println!("team-relay listening on {bind}");
    team_relay::Relay::new(key.into_bytes()).run(&sock);
}
