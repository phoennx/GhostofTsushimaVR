// An exception boundary for optional native effects only. The rest of the mod
// remains compiled without MS extensions or C++ exceptions.
#include <windows.h>

int gotvr_fragment_call(int (*work)(void *),void *context) {
#if defined(_MSC_VER) || (defined(__clang__) && defined(_WIN32))
    __try {
        return work(context);
    } __except (GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ?
                    EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return -1;
    }
#else
    // GCC cross-builds cannot emit the MS SEH guard. Leave optional native
    // calls off on those builds instead of running an unguarded worker.
    (void)work;
    (void)context;
    return -2;
#endif
}
