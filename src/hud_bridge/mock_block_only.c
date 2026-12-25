#include <stddef.h>

typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage    DBusMessage;
typedef struct DBusError      DBusError;
typedef unsigned int          dbus_uint32_t;

extern dbus_uint32_t dbus_message_get_serial(DBusMessage *msg);
extern void          dbus_message_set_serial(DBusMessage *msg, dbus_uint32_t serial);
extern DBusMessage  *dbus_message_new_method_return(DBusMessage *method_call);

static int g_mock_block_calls = 0;

DBusMessage *dbus_connection_send_with_reply_and_block(
    DBusConnection *conn, DBusMessage *msg, int timeout_ms, DBusError *error)
{
    (void)conn; (void)timeout_ms; (void)error;
    g_mock_block_calls++;
    if (msg && dbus_message_get_serial(msg) == 0U) {
        dbus_message_set_serial(msg, 0x1234U);
    }
    return msg ? dbus_message_new_method_return(msg) : NULL;
}

int mock_block_get_calls(void) { return g_mock_block_calls; }
