#pragma once

// Finding out whether there is a newer version, and installing it: a small signed file of the latest GitHub release
// names it. The first half is pure code. Main thread only, except openPackage().

#include <stdint.h>
#include <functional>
#include <memory>
#include <string>
#include <windows.h>
#include "PanelMessages.h"

// "year.month.day" or "year.month.day.n" with n from 1 to 999, no leading zeros. out[3] is 0 without an n.
bool parseVersion( const std::string& s, int out[4] );
int  compareVersions( const std::string& a, const std::string& b );     // < 0, 0 or > 0; both valid

static constexpr size_t   MAX_SIGNED_UPDATE = 4096;                 // bytes
static constexpr uint64_t MAX_PACKAGE_SIZE  = 100 * 1024 * 1024;

struct UpdateInfo { std::string version, sha256; uint64_t size = 0; };  // of the package; sha256 in lowercase hex

// The text is what installer/sign-update.sh writes: the signature's r and s as 128 hex characters, a newline, and the
// signed JSON. Checks the signature before it looks at the JSON. `error` says why not, for the log.
bool parseSignedUpdate( const std::string& text, const std::string& publicKeyHex, UpdateInfo& out, std::string& error );

// X and Y of the ECDSA P-256 key that signs releases, as 128 hex characters. All zeros: there is no key yet.
extern const char* const UPDATE_PUBLIC_KEY;

// Where to look. `version` is the one to compare with; `why` says why not, if it isn't enabled.
struct UpdateSource { bool enabled = false; std::string version, baseUrl, publicKey, why; };

// `env` returns an environment variable or "". SLIDE_GUIDE_TEST_VERSION, SLIDE_GUIDE_TEST_UPDATE_URL and
// SLIDE_GUIDE_TEST_UPDATE_KEY count only when the version is "dev" and all three are set.
UpdateSource updateSource( const std::string& appVersion, const std::string& builtInKey, const std::function<std::string(const char*)>& env );

// Opens a downloaded package if it is the signed one, else returns INVALID_HANDLE_VALUE and why: `message` for the user, `detail` for the log. While
// the handle is open nobody can change, replace or delete the file, so what was checked is what runs. Any thread.
HANDLE openPackage( const std::wstring& path, const UpdateInfo& info, std::string& message, std::string& detail );

// Where packages are downloaded to. Not the settings folder: every write there reloads the config. Empty if unknown.
std::wstring updateFolder();

// Handles the command line of the updater, which startPackage() starts: waits until the app has ended, installs the
// package and starts the app again. False if it is another command line. Call before anything else.
bool updateCommandLine( int& exitCode );

// Checks at the start and on request, and downloads on request, each on a thread of its own, and holds what the Slide Guide window shows about it
class Updater
{
public:
    explicit Updater( const std::wstring& folder ) : m_folder( folder ) {}

    // Returns at once. Also deletes the package downloaded before. Without `automatic` it only checks when asked to.
    void start( const UpdateSource& source, bool automatic );
    void tick();                                // every frame

    // The user asks for a check, whose result shows in state() also if there is nothing new. False during a download.
    bool check();
    // Starts the download. False if this version isn't the one on offer, or it is already busy.
    bool install( const std::string& version );
    // Every frame after tick(). Once the checked package is ready: starts the updater, unless iRacing runs. True if the
    // app should exit now, so that its files can be replaced.
    bool startPackage( bool simRunning );

    const PanelUpdate& state() const { return m_state; }

private:
    struct Job;
    void request();
    void fail( const std::string& error, const std::string& detail );

    const std::wstring   m_folder;
    std::shared_ptr<Job> m_job;     // while checking or downloading; shared with the thread
    bool                 m_asked = false;   // the user is waiting for the check
    UpdateSource         m_source;
    UpdateInfo           m_info;    // the newer version, if there is one
    PanelUpdate          m_state;
};
