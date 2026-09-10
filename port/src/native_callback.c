#include "native_callback.h"
#include "pc_io.h"
#include <windows.h>

int GS_NativeCallbackIsExecutable(void const *callback)
{
    MEMORY_BASIC_INFORMATION info;
    DWORD protection;

    if (callback == NULL || GS_NativeIsStageOverlayPointer(callback)) return 0;
    if (VirtualQuery(callback, &info, sizeof(info)) == 0) return 0;
    if (info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD) != 0) return 0;
    protection = info.Protect & ~(PAGE_NOCACHE | PAGE_WRITECOMBINE);
    return protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
}
