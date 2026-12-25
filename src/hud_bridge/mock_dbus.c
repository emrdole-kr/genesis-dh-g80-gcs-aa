#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

typedef unsigned char u8;
typedef unsigned int u32;

struct MockMsg {
    char dest[64];
    char path[64];
    char iface[64];
    char member[64];
    int has_byte;
    u8 byte_val;
    int has_array;
    u8 arr[128];
    int arr_len;
    u32 serial;
};

struct MockIter {
    struct MockMsg *msg;
    int is_sub;
};

static int g_fake_conn = 1;
static int g_boot_calls = 0;
static u8 g_last_boot_byte = 0xff;
static int g_cantp_calls = 0;
static u8 g_cantp_hist[32][128];
static int g_cantp_len[32];
static int g_block_calls = 0;
static int g_fake_reply_obj = 0x77BB;
static int g_can_pipe_r = -1;
static int g_can_pipe_w = -1;

void *dbus_bus_get_private(int type, void *err) {
    (void)type; (void)err;
    return &g_fake_conn;
}

void dbus_connection_set_exit_on_disconnect(void *conn, int exit_on_disconnect) {
    (void)conn; (void)exit_on_disconnect;
}

void *dbus_message_new_method_call(const char *dest, const char *path, const char *iface, const char *member) {
    struct MockMsg *m = (struct MockMsg *)calloc(1, sizeof(*m));
    strncpy(m->dest, dest ? dest : "", 63);
    strncpy(m->path, path ? path : "", 63);
    strncpy(m->iface, iface ? iface : "", 63);
    strncpy(m->member, member ? member : "", 63);
    return m;
}

void dbus_message_iter_init_append(void *msg, void *iter) {
    struct MockIter *it = (struct MockIter *)iter;
    it->msg = (struct MockMsg *)msg;
    it->is_sub = 0;
}

int dbus_message_iter_append_basic(void *iter, int type, const void *value) {
    struct MockIter *it = (struct MockIter *)iter;
    if (type == 'y' && value) {
        it->msg->has_byte = 1;
        it->msg->byte_val = *(const u8 *)value;
        return 1;
    }
    return 0;
}

int dbus_message_iter_open_container(void *iter, int type, const char *sig, void *sub) {
    (void)type; (void)sig;
    struct MockIter *it = (struct MockIter *)iter;
    struct MockIter *s = (struct MockIter *)sub;
    s->msg = it->msg;
    s->is_sub = 1;
    return 1;
}

int dbus_message_iter_append_fixed_array(void *iter, int type, const void *value, int n_elems) {
    struct MockIter *it = (struct MockIter *)iter;
    if (type == 'y' && value && n_elems >= 0 && n_elems <= 128) {
        const u8 *ptr = *(const u8 * const *)value;
        memcpy(it->msg->arr, ptr, (size_t)n_elems);
        it->msg->arr_len = n_elems;
        it->msg->has_array = 1;
        return 1;
    }
    return 0;
}

int dbus_message_iter_close_container(void *iter, void *sub) {
    (void)iter; (void)sub;
    return 1;
}

int dbus_connection_send(void *conn, void *msg, u32 *serial) {
    (void)conn;
    struct MockMsg *m = (struct MockMsg *)msg;
    if (serial) *serial = 1;
    if (strcmp(m->member, "LgeDBus_AppBootComplete") == 0) {
        printf("[mock_dbus] AppBootComplete dest=%s path=%s iface=%s has_byte=%d val=0x%02x\n",
               m->dest, m->path, m->iface, m->has_byte, m->byte_val);
        if (strcmp(m->dest, "com.lge.car.micom") == 0 &&
            strcmp(m->path, "/System") == 0 &&
            strcmp(m->iface, "com.lge.car.micom.system") == 0 &&
            m->has_byte) {
            g_boot_calls++;
            g_last_boot_byte = m->byte_val;
        }
    } else if (strcmp(m->member, "LgeDBus_CANTPSendMsg") == 0) {
        printf("[mock_dbus] CANTPSendMsg len=%d DATA=", m->arr_len);
        for (int i = 0; i < m->arr_len; i++) printf("%02x ", m->arr[i]);
        printf("\n");
        if (g_cantp_calls < 32) {
            memcpy(g_cantp_hist[g_cantp_calls], m->arr, (size_t)m->arr_len);
            g_cantp_len[g_cantp_calls] = m->arr_len;
        }
        g_cantp_calls++;
    }
    return 1;
}

const char *dbus_message_get_member(void *msg) {
    struct MockMsg *m = (struct MockMsg *)msg;
    return m ? m->member : NULL;
}

void *dbus_message_new_method_return(void *msg) {
    (void)msg;
    return &g_fake_reply_obj;
}

u32 dbus_message_get_serial(void *msg) {
    struct MockMsg *m = (struct MockMsg *)msg;
    return m ? m->serial : 0U;
}

void dbus_message_set_serial(void *msg, u32 serial) {
    struct MockMsg *m = (struct MockMsg *)msg;
    if (m) m->serial = serial;
}

int dbus_message_iter_init(void *msg, void *iter) {
    struct MockMsg *m = (struct MockMsg *)msg;
    struct MockIter *it = (struct MockIter *)iter;
    if (!m || !it) return 0;
    it->msg = m;
    it->is_sub = 0;
    return m->has_array ? 1 : 0;
}

int dbus_message_iter_get_arg_type(void *iter) {
    struct MockIter *it = (struct MockIter *)iter;
    if (!it || !it->msg || !it->msg->has_array) return 0;
    return it->is_sub ? 'y' : 'a';
}

void dbus_message_iter_recurse(void *iter, void *sub) {
    struct MockIter *it = (struct MockIter *)iter;
    struct MockIter *s = (struct MockIter *)sub;
    s->msg = it->msg;
    s->is_sub = 1;
}

void dbus_message_iter_get_fixed_array(void *iter, void *value, int *n_elems) {
    struct MockIter *it = (struct MockIter *)iter;
    if (it && it->msg && it->msg->has_array) {
        *(const u8 **)value = it->msg->arr;
        *n_elems = it->msg->arr_len;
    } else {
        *(const u8 **)value = NULL;
        *n_elems = 0;
    }
}

void *dbus_connection_send_with_reply_and_block(void *conn, void *msg, int timeout_ms, void *error) {
    (void)conn; (void)msg; (void)timeout_ms; (void)error;
    g_block_calls++;
    return &g_fake_reply_obj;
}

/* Mock libc socket(PF_CAN=29) for AppProjection CQCANController simulation.
 * Does NOT affect libaa_hud_bridge.so's own raw socketcall syscall! */
int socket(int domain, int type, int protocol) {
    (void)type; (void)protocol;
    if (domain == 29) {
        int p[2];
        if (pipe(p) == 0) {
            fcntl(p[0], F_SETFL, fcntl(p[0], F_GETFL, 0) | O_NONBLOCK);
            g_can_pipe_r = p[0];
            g_can_pipe_w = p[1];
            return p[1];
        }
    }
    return -1;
}

int mock_read_can_pipe(void *buf, unsigned int len) {
    if (g_can_pipe_r < 0) return -1;
    return (int)read(g_can_pipe_r, buf, len);
}

int mock_dbus_get_block_calls(void) { return g_block_calls; }
void *mock_dbus_get_fake_reply_ptr(void) { return &g_fake_reply_obj; }

void dbus_connection_flush(void *conn) { (void)conn; }
void dbus_message_unref(void *msg) { free(msg); }

int mock_dbus_get_boot_calls(void) { return g_boot_calls; }
u8  mock_dbus_get_last_boot_byte(void) { return g_last_boot_byte; }
int mock_dbus_get_cantp_calls(void) { return g_cantp_calls; }
int mock_dbus_get_cantp_pkt(int idx, u8 *out) {
    if (idx < 0 || idx >= g_cantp_calls || idx >= 32) return -1;
    memcpy(out, g_cantp_hist[idx], (size_t)g_cantp_len[idx]);
    return g_cantp_len[idx];
}
