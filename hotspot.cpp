#include "hotspot.h"
#include <roapi.h>
#include <windows.networking.connectivity.h>
#include <windows.networking.networkoperators.h>

namespace hotspot {
namespace {
using namespace ABI::Windows::Networking::Connectivity;
using namespace ABI::Windows::Networking::NetworkOperators;
using Operation = ABI::Windows::Foundation::IAsyncOperation<NetworkOperatorTetheringOperationResult*>;
enum class Action { Query, Start, Stop };

template<class T> struct Ref {
    T* p = nullptr;
    Ref() = default;
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    ~Ref() { if (p) p->Release(); }
    T* operator->() const { return p; }
};

template<class T, size_t N>
HRESULT Factory(const wchar_t (&name)[N], Ref<T>& result) {
    HSTRING_HEADER header;
    HSTRING id;
    HRESULT hr = WindowsCreateStringReference(name, static_cast<UINT32>(N - 1), &header, &id);
    if (FAILED(hr)) return hr;
    return RoGetActivationFactory(id, IID_PPV_ARGS(&result.p));
}

Result Failure(HRESULT hr, unsigned detail = 0) {
    return { State::Failed, 0, hr, detail };
}

// Only poll while an actual start or stop is pending. We avoid a completion
// callback that could outlive the worker after cancellation or a timeout.
HRESULT WaitForOperation(Operation* op, HANDLE cancel) {
    Ref<IAsyncInfo> info;
    HRESULT hr = op->QueryInterface(IID_PPV_ARGS(&info.p));
    if (FAILED(hr)) return hr;
    const ULONGLONG start = GetTickCount64();
    for (;;) {
        AsyncStatus status;
        hr = info->get_Status(&status);
        if (FAILED(hr)) return hr;
        if (status == AsyncStatus::Completed) return S_OK;
        if (status == AsyncStatus::Canceled) return HRESULT_FROM_WIN32(ERROR_CANCELLED);
        if (status == AsyncStatus::Error) {
            HRESULT error;
            hr = info->get_ErrorCode(&error);
            return FAILED(hr) ? hr : (FAILED(error) ? error : E_FAIL);
        }
        if (GetTickCount64() - start >= 60000) {
            info->Cancel();
            return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        }
        if (cancel) {
            const DWORD wait = WaitForSingleObject(cancel, 100);
            if (wait != WAIT_TIMEOUT) {
                const DWORD error = wait == WAIT_FAILED ? GetLastError() : ERROR_CANCELLED;
                info->Cancel();
                return HRESULT_FROM_WIN32(error);
            }
        } else {
            Sleep(100);
        }
    }
}

Result ReadClients(INetworkOperatorTetheringManager* manager) {
    UINT32 clients = 0;
    HRESULT hr = manager->get_ClientCount(&clients);
    return { State::On, FAILED(hr) ? 0u : clients, hr, 0 };
}

Result Run(Action action, HANDLE cancel) {
    Ref<INetworkInformationStatics> network;
    HRESULT hr = Factory(RuntimeClass_Windows_Networking_Connectivity_NetworkInformation, network);
    if (FAILED(hr)) return Failure(hr);
    Ref<IConnectionProfile> profile;
    hr = network->GetInternetConnectionProfile(&profile.p);
    if (FAILED(hr)) return Failure(hr);
    if (!profile.p) return { State::NoConnection, 0, S_OK, 0 };

    Ref<INetworkOperatorTetheringManagerStatics2> factory;
    hr = Factory(RuntimeClass_Windows_Networking_NetworkOperators_NetworkOperatorTetheringManager, factory);
    if (FAILED(hr)) return Failure(hr);
    if (action == Action::Start) {
        TetheringCapability capability;
        hr = factory->GetTetheringCapabilityFromConnectionProfile(profile.p, &capability);
        if (FAILED(hr)) return Failure(hr);
        if (capability != TetheringCapability_Enabled)
            return { State::Unavailable, 0, S_OK, static_cast<unsigned>(capability) };
    }

    // Share one profile/manager for both state and client count. Reacquire it
    // on the next check, since Windows can change the active uplink at any time.
    Ref<INetworkOperatorTetheringManager> manager;
    hr = factory->CreateFromConnectionProfile(profile.p, &manager.p);
    if (FAILED(hr)) return Failure(hr);
    if (!manager.p) return Failure(E_UNEXPECTED);
    TetheringOperationalState state;
    hr = manager->get_TetheringOperationalState(&state);
    if (FAILED(hr)) return Failure(hr);
    if (state == TetheringOperationalState_InTransition) return { State::Busy, 0, S_OK, 0 };
    if (state == TetheringOperationalState_On && action != Action::Stop)
        return ReadClients(manager.p);
    if (state == TetheringOperationalState_Off && action != Action::Start)
        return { State::Off, 0, S_OK, 0 };
    if (action == Action::Query) return { State::Unknown, 0, S_OK, 0 };
    if (cancel && WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT)
        return Failure(HRESULT_FROM_WIN32(ERROR_CANCELLED));

    Ref<Operation> op;
    hr = action == Action::Start ? manager->StartTetheringAsync(&op.p)
                                 : manager->StopTetheringAsync(&op.p);
    if (FAILED(hr)) return Failure(hr);
    if (!op.p) return Failure(E_UNEXPECTED);
    hr = WaitForOperation(op.p, cancel);
    if (FAILED(hr)) return Failure(hr);
    Ref<INetworkOperatorTetheringOperationResult> result;
    hr = op->GetResults(&result.p);
    if (FAILED(hr)) return Failure(hr);
    if (!result.p) return Failure(E_UNEXPECTED);
    TetheringOperationStatus status;
    hr = result->get_Status(&status);
    if (FAILED(hr)) return Failure(hr);
    if (status == TetheringOperationStatus_OperationInProgress)
        return { State::Busy, 0, S_OK, 0 };
    if (status != TetheringOperationStatus_Success &&
        !(action == Action::Start && status == TetheringOperationStatus_AlreadyOn))
        return Failure(E_FAIL, static_cast<unsigned>(status));
    if (action == Action::Stop) return { State::Off, 0, S_OK, 0 };
    return ReadClients(manager.p);
}
}

Result Query() { return Run(Action::Query, nullptr); }
Result Start(HANDLE cancel) { return Run(Action::Start, cancel); }
Result Stop(HANDLE cancel) { return Run(Action::Stop, cancel); }

#ifdef BENCH
HRESULT ReadTimeout(bool* enabled) {
    if (!enabled) return E_POINTER;
    Ref<INetworkOperatorTetheringManagerStatics4> factory;
    HRESULT hr = Factory(RuntimeClass_Windows_Networking_NetworkOperators_NetworkOperatorTetheringManager, factory);
    if (FAILED(hr)) return hr;
    boolean value;
    hr = factory->IsNoConnectionsTimeoutEnabled(&value);
    if (SUCCEEDED(hr)) *enabled = value != 0;
    return hr;
}

HRESULT RestoreTimeout(bool enabled) {
    Ref<INetworkOperatorTetheringManagerStatics4> factory;
    HRESULT hr = Factory(RuntimeClass_Windows_Networking_NetworkOperators_NetworkOperatorTetheringManager, factory);
    if (FAILED(hr)) return hr;
    return enabled ? factory->EnableNoConnectionsTimeout() : factory->DisableNoConnectionsTimeout();
}
#endif
}
