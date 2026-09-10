#include "pc_runtime.h"
#include "pc_io.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <windows.h>
#include <shlobj.h>

namespace
{
    std::filesystem::path UserDirectory;
    bool ErrorLogOpen;

    /* freopen closes the stream it was given even when it fails, so a failed
       redirect leaves stdout or stderr unusable and the next write to it takes
       the process out.  Fall back to the null device, which always opens. */
    bool Redirect( std::filesystem::path const &path, FILE *stream )
    {
        FILE *reopened = nullptr;
        if( _wfreopen_s( &reopened, path.c_str(), L"w", stream ) == 0 &&
            reopened != nullptr ) return true;
        _wfreopen_s( &reopened, L"NUL", L"w", stream );
        return false;
    }
}

extern "C" void GS_PC_RuntimeInitialize( void )
{
    /* Two copies of the game share one log directory and overwrite each
       other's logs, so allow a private one per process. */
    if( wchar_t const *directory = GS_EnvironmentWide( L"GUY_SAVAGE_USER_DIR" ) ){
        UserDirectory = directory;
    }else{
        wchar_t folder[ MAX_PATH ];
        if( FAILED( SHGetFolderPathW( nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE,
            nullptr, SHGFP_TYPE_CURRENT, folder ) ) ) return;
        UserDirectory = std::filesystem::path( folder ) / L"GuySavage";
    }
    std::error_code error;
    std::filesystem::create_directories( UserDirectory, error );
    if( error ) return;
    Redirect( UserDirectory / L"game.log", stdout );
    ErrorLogOpen = Redirect( UserDirectory / L"error.log", stderr );
    std::setvbuf( stderr, nullptr, _IONBF, 0 );
}

extern "C" wchar_t const *GS_PC_UserDirectory( void )
{
    return UserDirectory.c_str();
}

/* The one message a player who double-clicked ever sees, so it says which of
   the two startup failures happened and names the folder that was searched.
   A hidden host has nobody to read it, and would only stall the harness. */
extern "C" void GS_PC_StartupError( void )
{
    std::wstring message;
    wchar_t const *searched = GS_NativeGameDataSearchPath();
    if( GS_NativeGameDataRoot() == nullptr && searched != nullptr ){
        message = L"Guy Savage could not find its prepared game data.\n\nIt looked in:\n    ";
        message += searched;
        message += L"\n\nPut the prepared data folder beside guy-savage.exe and call it "
            L"\"data\", or set GUY_SAVAGE_DATA_ROOT to wherever it is.";
    }else{
        message = L"Guy Savage could not start. It needs a graphics adapter and driver "
            L"with Direct3D 11 support.";
    }
    if( ErrorLogOpen ){
        message += L"\n\nDetails: ";
        message += ( UserDirectory / L"error.log" ).wstring();
    }
    if( GS_EnvironmentWide( L"GS_HOST_HIDDEN" ) == nullptr ){
        MessageBoxW( nullptr, message.c_str(), L"Guy Savage", MB_OK | MB_ICONERROR );
    }
    ExitProcess( 1 );
}
