#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdint.h>

/* Minimal ABI-exact declarations for real libdbus-1.so.3 (no -dev headers needed) */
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

#ifdef USE_MOCK_BLOCK_SHIM
extern int mock_block_get_calls(void);
#endif

static void set_active(int active) {
    int fd = open("/tmp/aa_nav_active", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        const char *s = active ? "1\n" : "0\n";
        if (write(fd, s, 2) < 0) {
            perror("write");
        }
        close(fd);
    }
}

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
    static const uint8_t pkt_49b[6] = { 0x04, 0x9b, 0x03, 0xf4, 0x00, 0x00 };
    static const uint8_t pkt_483[7] = { 0x04, 0x83, 0x04, 0x01, 0x02, 0x03, 0x04 };
    DBusError err;
    memset(&err, 0, sizeof(err));

    set_active(1);

    /* 1. REAL 0x49B packet with serial == 0: MUST NOT abort under DBUS_FATAL_WARNINGS=1! */
    DBusMessage *m49b = build_cantp_msg(pkt_49b, (int)sizeof(pkt_49b));
    if (!m49b) {
        printf("FAIL: build_cantp_msg(0x49B) returned NULL\n");
        return 1;
    }
    if (dbus_message_get_serial(m49b) != 0U) {
        printf("FAIL: expected fresh message serial == 0\n");
        return 1;
    }
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(NULL, m49b, 1000, &err);
    if (!reply) {
        printf("FAIL: 0x49B drop returned NULL reply!\n");
        return 1;
    }
    int rtype = dbus_message_get_type(reply);
    dbus_uint32_t rser = dbus_message_get_reply_serial(reply);
    printf("0x49B reply: type=%d reply_serial=0x%x (msg_serial=0x%x)\n",
           rtype, rser, dbus_message_get_serial(m49b));
    if (rtype != 2 /* DBUS_MESSAGE_TYPE_METHOD_RETURN */ || rser == 0U) {
        printf("FAIL: invalid METHOD_RETURN reply!\n");
        return 1;
    }
    dbus_message_unref(reply);
    dbus_message_unref(m49b);

#ifdef USE_MOCK_BLOCK_SHIM
    if (mock_block_get_calls() != 0) {
        printf("FAIL: 0x49B leaked through to real send_with_reply_and_block!\n");
        return 1;
    }
    /* 2. REAL 0x483 heartbeat packet while aa_nav_active==1: MUST PASS THROUGH! */
    DBusMessage *m483 = build_cantp_msg(pkt_483, (int)sizeof(pkt_483));
    if (!m483) {
        printf("FAIL: build_cantp_msg(0x483) returned NULL\n");
        return 1;
    }
    reply = dbus_connection_send_with_reply_and_block(NULL, m483, 1000, &err);
    if (!reply || mock_block_get_calls() != 1) {
        printf("FAIL: 0x483 heartbeat was WRONGLY dropped (calls=%d)!\n", mock_block_get_calls());
        return 1;
    }
    dbus_message_unref(reply);
    dbus_message_unref(m483);
    printf("PASS: 0x483 passed through while 0x49B dropped (real libdbus iterators)\n");
#else
    (void)pkt_483;
    printf("PASS: pure real libdbus-1.so.3 0x49B serial==0 drop returned valid METHOD_RETURN with ZERO abort!\n");
#endif

    printf("REAL_DBUS_V48_TEST_PASS\n");
    return 0;
}
