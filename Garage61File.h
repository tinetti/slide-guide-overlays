#pragma once

// Reads the lap in a CSV file exported from Garage 61. No config, window or iRacing session, so any thread can use it.

#include <functional>
#include <string>
#include "IbtFile.h"

// One lap, without track and car: the file has only display names, not the ones laps are saved under. `track` and `car`
// in the result are those from the file name, empty if somebody renamed it. The rest is as for ibtReadLaps().
IbtLaps garage61ReadLap( const std::wstring& path, const SlipGeom& geom, const std::function<bool(int percent)>& progress );

// Whether both (UTF-8) name the same track or car. Compares letters and digits only, without case. False if either is empty.
bool    garage61SameName( const std::string& a, const std::string& b );
