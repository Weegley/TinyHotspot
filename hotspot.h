#pragma once
#include <windows.h>

// Call from an MTA worker. Query does not change any Windows settings.
namespace hotspot {
enum class State { Unknown, Off, On, Busy, NoConnection, Unavailable, Failed };

struct Result {
    State state;
    unsigned clients;
    HRESULT error;
    // TetheringCapability for Unavailable, TetheringOperationStatus for Failed.
    unsigned detail;
};

Result Query();
Result Start(HANDLE cancel = nullptr);
Result Stop(HANDLE cancel = nullptr);
#ifdef BENCH
HRESULT ReadTimeout(bool* enabled);
HRESULT RestoreTimeout(bool enabled);
#endif
}
