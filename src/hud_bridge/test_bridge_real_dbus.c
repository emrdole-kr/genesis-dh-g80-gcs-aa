#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>

typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage    DBusMessage;
typedef unsigned int          dbus_uint32_t;
typedef int                   dbus_bool_t;

typedef struct {
    dbus_uint32_t dummy1;
    void *dummy2;
    dbus_uint32_t dummy3;
    int dummy4;
    int dummy5;
    int dummy6;
    int dummy7;
    int dummy8;
    int dummy9;
    int dummy10;
    int dummy11;
    int pad1;
    int pad2;
    void *pad3;
} DBusMessageIter;

typedef struct {
    const char *name;
    const char *message;
    unsigned int dummy1 : 1;
    unsigned int dummy2 : 1;
    unsigned int dummy3 : 1;
    unsigned int dummy4 : 1;
    unsigned int dummy5 : 1;
    void *padding1;
} DBusError;

extern DBusMessage *dbus_message_new_method_call(const char *dest, const char *path,
                                                  const char *iface, const char *method);
extern void         dbus_message_iter_init_append(DBusMessage *msg, DBusMessageIter *iter);
extern dbus_bool_t  dbus_message_iter_open_container(DBusMessageIter *iter, int type,
                                                     const char *contained_sig, DBusMessageIter *sub);
extern dbus_bool_t  dbus_message_iter_append_fixed_array(DBusMessageIter *sub, int elem_type,
                                                         const void *value, int n_elems);
extern dbus_bool_t  dbus_message_iter_close_container(DBusMessageIter *iter, DBusMessageIter *sub);
extern DBusMessage *dbus_connection_send_with_reply_and_block(DBusConnection *conn, DBusMessage *msg,
                                                              int timeout_ms, DBusError *error);
extern int          dbus_message_get_type(DBusMessage *msg);
extern dbus_uint32_t dbus_message_get_serial(DBusMessage *msg);
extern dbus_uint32_t dbus_message_get_reply_serial(DBusMessage *msg);
extern void         dbus_message_unref(DBusMessage *msg);
extern int          mock_block_get_calls(void);

static DBusMessage *build_cantp_msg(const uint8_t *bytes, int len) {
    DBusMessage *msg = dbus_message_new_method_call(
        "com.lge.car.micom", "/Dtc", "com.lge.car.micom.dtc", "LgeDBus_CANTPSendMsg");
    if (!msg) return NULL;
    DBusMessageIter iter, sub;
    dbus_message_iter_init_append(msg, &iter);
    if (!dbus_message_iter_open_container(&iter, 'a', "y", &sub)) return NULL;
    const uint8_t *p = bytes;
    if (!dbus_message_iter_append_fixed_array(&sub, 'y', &p, len)) return NULL;
    if (!dbus_message_iter_close_container(&iter, &sub)) return NULL;
    return msg;
}

int main(void) {
    static const uint8_t pkt_490[] = { 0x04, 0x90, 0x04, 0x41, 0x00, 0x42, 0x00 };
    static const uint8_t pkt_485[] = { 0x04, 0x85, 0x05, 0x03, 0x43, 0x00, 0x44, 0x00 };
    DBusError err;
    memset(&err, 0, sizeof(err));

    /* 1. REAL 0x490 packet with serial == 0: MUST intercept & return valid METHOD_RETURN under DBUS_FATAL_WARNINGS=1! */
    DBusMessage *m490 = build_cantp_msg(pkt_490, (int)sizeof(pkt_490));
    if (!m490) { printf("FAIL: build_cantp_msg(0x490) returned NULL\n"); return 1; }
    if (dbus_message_get_serial(m490) != 0U) { printf("FAIL: expected serial == 0\n"); return 1; }
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(NULL, m490, 1000, &err);
    if (!reply) { printf("FAIL: 0x490 intercept returned NULL!\n"); return 1; }
    int rtype = dbus_message_get_type(reply);
    dbus_uint32_t rser = dbus_message_get_reply_serial(reply);
    printf("0x490 reply: type=%d reply_serial=0x%x (msg_serial=0x%x)\n",
           rtype, rser, dbus_message_get_serial(m490));
    if (rtype != 2 || rser == 0U || mock_block_get_calls() != 0) {
        printf("FAIL: invalid 0x490 intercept (type=%d rser=0x%x calls=%d)!\n",
               rtype, rser, mock_block_get_calls());
        return 1;
    }
    dbus_message_unref(reply);
    dbus_message_unref(m490);

    /* 2. REAL 0x485 BT packet: MUST PASS THROUGH untouched! */
    DBusMessage *m485 = build_cantp_msg(pkt_485, (int)sizeof(pkt_485));
    if (!m485) { printf("FAIL: build_cantp_msg(0x485) returned NULL\n"); return 1; }
    reply = dbus_connection_send_with_reply_and_block(NULL, m485, 1000, &err);
    if (!reply || mock_block_get_calls() != 1) {
        printf("FAIL: 0x485 was WRONGLY intercepted (calls=%d)!\n", mock_block_get_calls());
        return 1;
    }
    dbus_message_unref(reply);
    dbus_message_unref(m485);

    printf("PASS: bridge intercepted real libdbus 0x490 (serial==0) and passed 0x485!\n");
    printf("BRIDGE_REAL_DBUS_V48_TEST_PASS\n");
    return 0;
}
