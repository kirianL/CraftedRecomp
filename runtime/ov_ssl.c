// nn::ssl on the host. Yoshi's Crafted World (UE4 4.18.3, NintendoSDK 4.4.1) calls nn::ssl::Initialize during
// nnMain, before UE4's file system startup ends: the SDK's nn::ssl client connects to the "ssl" service through sm:.
// the game never reaches it, so the runtime had no "ssl" service at all.
//
// The SSL service is not needed to boot the game offline: nn::ssl::Initialize only connects and opens a session.
// This file answers those setup commands with neutral values, like ov_services.c does for the other services, and
// logs every command so the next one the game sends is a named fatal with its id (ipc_unimplemented).
#include "ipc.h"
#include "host.h"

void ssl_manager_handler(IpcSession *s, const IpcRequest *rq, IpcResponse *rs) {
    (void)rs;
    switch (rq->cmd) {
    case 5:   // SetInterfaceVersion(u32 version): ServiceSession::Initialize passes 1
        rt_log("ssl: SetInterfaceVersion(%u)", IPC_ARG(rq, uint32_t, 0));
        return;
    default:
        ipc_unimplemented(s, rq);
    }
}
