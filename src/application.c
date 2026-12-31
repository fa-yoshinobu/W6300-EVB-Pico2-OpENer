#include "generic_networkhandler.h"
#include "cipethernetlink.h"
#include "ciptcpipinterface.h"
#include "cipconnectionobject.h"
#include "cipidentity.h"
#include "cipioconnection.h"
#include "appcontype.h"
#include "devicedata.h"
#include "io_hal.h"

static uint8_t inputs[INPUT_SIZE], outputs[OUTPUT_SIZE];

static bool online;
static ns_state network = NS_IDLE;

EipStatus ApplicationInitialization(void) {
    if (!CreateAssemblyObject(INPUT_ID, inputs, sizeof inputs) ||
        !CreateAssemblyObject(OUTPUT_ID, outputs, sizeof outputs) ||
        !CreateAssemblyObject(CONFIG_ID, NULL, CONFIG_SIZE) ||
        !CreateAssemblyObject(INPUT_ONLY_ID, NULL, 0) ||
        !CreateAssemblyObject(LISTEN_ONLY_ID, NULL, 0)) return kEipStatusError;

    ConfigureExclusiveOwnerConnectionPoint(0, OUTPUT_ID, INPUT_ID, CONFIG_ID);
    ConfigureInputOnlyConnectionPoint(0, INPUT_ONLY_ID, INPUT_ID, CONFIG_ID);
    ConfigureListenOnlyConnectionPoint(0, LISTEN_ONLY_ID, INPUT_ID, CONFIG_ID);
    return kEipStatusOk;
}

void application_online(bool connected) {
    online = connected;
    io_set_status(MS_READY, online ? network : NS_OFFLINE);
}

// OpENer keeps a timed-out connection for the scanner that opened it. Without this,
// no other scanner could become the owner until the board restarts.
static void release_timed_out(void) {
    for (DoublyLinkedListNode *node = connection_list.first, *next; node; node = next) {
        next = node->next;
        CipConnectionObject *c = node->data;
        if (ConnectionObjectIsTypeIOConnection(c) && ConnectionObjectGetState(c) == kConnectionObjectStateTimedOut) {
            CloseCommunicationChannelsAndRemoveFromActiveConnectionsList(c);
        }
    }
}

// OpENer sets the extended device status (Identity attribute 5) only when output data
// arrives, so it would report RUN for ever after the last connection has gone.
static void update_identity_status(void) {
    bool connected = false;
    for (DoublyLinkedListNode *node = connection_list.first; node; node = node->next) {
        CipConnectionObject *c = node->data;
        if (!ConnectionObjectIsTypeIOConnection(c) ||
            ConnectionObjectGetState(c) != kConnectionObjectStateEstablished) continue;
        if (c->consumed_path.instance_id == OUTPUT_ID) return; // The owner's data sets RUN or IDLE.
        connected = true;
    }
    CipIdentityExtendedStatus status = network == NS_TIMEOUT ? kStatusAtLeastOneFaultedIoConnection
        : connected ? kAtLeastOneIoConnectionEstablishedAllInIdleMode : kNoIoConnectionsEstablished;
    if (g_identity.ext_status != status) CipIdentitySetExtendedDeviceStatus(status);
}

void HandleApplication(void) {
    release_timed_out();
    update_identity_status();
    if (network != NS_IDLE) return;
    // Close callbacks run before the connection is removed from the list.
    for (DoublyLinkedListNode *node = connection_list.first; node; node = node->next) {
        CipConnectionObject *c = node->data;
        if (c->produced_path.instance_id == INPUT_ID &&
            ConnectionObjectGetState(c) == kConnectionObjectStateEstablished) {
            network = NS_CONNECTED;
            break;
        }
    }
    io_set_status(MS_READY, online ? network : NS_OFFLINE);
}
void RunIdleChanged(EipUint32 value) {}
EipStatus ResetDevice(void) { return kEipStatusError; }
EipStatus ResetDeviceToInitialConfiguration(void) { return kEipStatusError; }

void CheckIoConnectionEvent(unsigned out, unsigned in, IoConnectionEvent event) {
    if (event == kIoConnectionEventOpened) network = NS_CONNECTED;
    else if (event == kIoConnectionEventTimedOut) network = NS_TIMEOUT;
    else {
        if (network != NS_TIMEOUT) network = NS_IDLE;
        return;
    }
    io_set_status(MS_READY, online ? network : NS_OFFLINE);
}

EipStatus AfterAssemblyDataReceived(CipInstance *instance) {
    if (instance->instance_number == CONFIG_ID) return kEipStatusOk;
    if (instance->instance_number != OUTPUT_ID) return kEipStatusError;
    io_write_outputs(outputs, sizeof outputs);
    return kEipStatusOk;
}

EipBool8 BeforeAssemblyDataSend(CipInstance *instance) {
    if (instance->instance_number != INPUT_ID) return false;
    io_read_inputs(inputs, sizeof inputs);
    return true;
}
