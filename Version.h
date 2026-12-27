#pragma once

// This build's version, "2026.12.27" or "2026.12.27.1", or "dev" when built without AppVersion:
//   msbuild slide-guide-overlays.sln ... /p:AppVersion=2026.12.27
const char* appVersion();
