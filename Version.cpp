#include "Version.h"

#define TEXT_OF_( x ) #x
#define TEXT_OF( x )  TEXT_OF_( x )

const char* appVersion()
{
#ifdef APP_VERSION  // set by iron.vcxproj for this file only, without quotes
    return TEXT_OF( APP_VERSION );
#else
    return "dev";
#endif
}
