#pragma once
#include "gotvr_shared.h"

// A wakeup hint only. The producer must always re-read the pose seqlock,
// including after a stale signal, host restart, or lost tracking.
namespace afw_pose_signal {
inline void name(wchar_t (&out)[96],DWORD game,DWORD host) {
    wchar_t suffix[40];
    _snwprintf(suffix,40,L"_afw_pose_%lu",host);
    suffix[39]=0;
    gvName(out,96,game,suffix);
}
struct Event {
    HANDLE handle{};
    Event()=default;
    Event(const Event&)=delete;
    Event& operator=(const Event&)=delete;
    void close(){if(handle)CloseHandle(handle);handle=nullptr;}
    ~Event(){close();}
};
// The host and its Turbo worker publish serially. Create only on first AFW
// use. Never take ownership of a name that was already present.
struct Writer : Event {
    bool attempted{};
    void notify(DWORD game) {
        if(!attempted){
            attempted=true;
            wchar_t key[96];name(key,game,GetCurrentProcessId());
            SetLastError(ERROR_SUCCESS);
            handle=CreateEventW(nullptr,FALSE,FALSE,key);
            if(handle && GetLastError()==ERROR_ALREADY_EXISTS)close();
        }
        if(handle)SetEvent(handle);
    }
};
// One consumer, the game tick. A missing event (legacy host included) is
// cheap. A different host gets its own name and bypasses the retry delay.
struct Reader : Event {
    DWORD owner{};
    ULONGLONG retryAt{};
    HANDLE get(DWORD host) {
        if(host!=owner){close();owner=host;retryAt=0;}
        if(handle || !host)return handle;
        const auto now=GetTickCount64();
        if(now>=retryAt){
            wchar_t key[96];name(key,GetCurrentProcessId(),host);
            handle=OpenEventW(SYNCHRONIZE,FALSE,key);
            retryAt=now+1000;
        }
        return handle;
    }
};
struct Poll {
    HANDLE event;
    unsigned signaled{};
    void wait() {
        // A slow tick often leaves one signal pending. Drain it by checking
        // the publication again. A permanently signaled event cannot spin.
        if(event && signaled<2) {
            const DWORD status=WaitForSingleObject(event,1);
            if(status==WAIT_OBJECT_0){++signaled;return;}
            if(status==WAIT_TIMEOUT){signaled=0;return;}
            event=nullptr;
        }
        Sleep(1);
    }
};
}
