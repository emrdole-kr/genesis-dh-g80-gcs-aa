#include <stdio.h>
#include <stdint.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int i32;

struct FakeNavEp {
    void *vtable;
    u8 opened;
    u8 chan;
    u8 pad[2];
    u32 unk1, unk2, unk3;
    u32 min_ms;
    u32 img_w;
    u32 img_h;
    u32 depth;
    u32 ctype;
};

static int g_real_route_v2_calls = 0;
static int g_queue_unenc_calls = 0;
static u8  g_queue_unenc_chan = 0xff;
static void *g_queue_unenc_router = NULL;
static u8  g_queue_unenc_buf[64];
static u32 g_queue_unenc_len = 0;
static int g_real_unexpected_calls = 0;
static int g_real_nav_focus_calls = 0;
static i32 g_last_nav_focus_type = -1;
static int g_real_app_req_focus_calls = 0;
static u8  g_last_app_req_focus = 0;
static int g_real_audio_start_calls = 0;
static int g_real_audio_stop_calls = 0;
static int g_real_audio_data_calls = 0;
static int g_real_ack_frames_calls = 0;
static i32 g_last_ack_sid = -1;
static u32 g_last_ack_cnt = 0;
static int g_real_set_audio_focus_calls = 0;
static i32 g_last_audio_focus_state = -1;
static u8  g_last_audio_focus_unsol = 0xff;
static int g_audio_focus_hist_cnt = 0;
static i32 g_audio_focus_hist_state[32];
static u8  g_audio_focus_hist_unsol[32];
static int g_real_handle_af_req_calls = 0;
static i32 g_last_af_req_type = -1;
static int g_real_media_route_calls = 0;
static int g_real_send_key_calls = 0;
static int g_real_stop_proj_calls = 0;
static int g_real_deinit_proj_calls = 0;
static int g_real_aa_main_shutdown_calls = 0;
static int g_real_gal_shutdown_calls = 0;
static int g_real_add_video_cfg_calls = 0;
static i32 g_last_video_res = -1;
static i32 g_last_video_fps = -1;
static i32 g_last_video_density = -1;

void _ZN24NavigationStatusEndpoint16addDiscoveryInfoEP24ServiceDiscoveryResponse(void *this_ptr, void *sdr) {
    (void)sdr;
    printf("[fake] addDiscoveryInfo this=%p\n", this_ptr);
}

void _ZN20ProtocolEndpointBase15onChannelOpenedEh(void *this_ptr, u8 chan) {
    struct FakeNavEp *ep = (struct FakeNavEp *)this_ptr;
    ep->opened = 1;
    ep->chan = chan;
    printf("[fake] onChannelOpened chan=%u\n", chan);
}

void _ZN20ProtocolEndpointBase15onChannelClosedEh(void *this_ptr, u8 chan) {
    struct FakeNavEp *ep = (struct FakeNavEp *)this_ptr;
    ep->opened = 0;
    printf("[fake] onChannelClosed chan=%u\n", chan);
}

void _ZN24NavigationStatusEndpoint5startEv(void *this_ptr) {
    struct FakeNavEp *ep = (struct FakeNavEp *)this_ptr;
    printf("[fake] start() opened=%u chan=%u\n", ep->opened, ep->chan);
}

i32 _ZN24NavigationStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE(
    void *this_ptr, u8 chan, u16 msg_id, const void *sp_buf)
{
    (void)this_ptr; (void)chan; (void)sp_buf;
    if (msg_id == 0x8006 || msg_id == 0x8007) {
        g_real_route_v2_calls++;
        return -253;
    }
    return (msg_id == 0x8003 || msg_id == 0x8004 || msg_id == 0x8005) ? 0 : -253;
}

void _ZN13MessageRouter24queueOutgoingUnencryptedEhPvj(void *router, u8 chan, void *buf, u32 len) {
    g_queue_unenc_calls++;
    g_queue_unenc_router = router;
    g_queue_unenc_chan = chan;
    g_queue_unenc_len = (len > 64) ? 64 : len;
    if (buf && g_queue_unenc_len > 0) memcpy(g_queue_unenc_buf, buf, g_queue_unenc_len);
    printf("[fake] queueOutgoingUnencrypted router=%p chan=%u len=%u\n", router, chan, len);
}

i32 _ZN10Controller18sendVersionRequestEv(void *this_ptr) {
    (void)this_ptr;
    printf("[fake] REAL sendVersionRequest (1.0) called!\n");
    return 0;
}

i32 _ZN13MessageRouter21sendUnexpectedMessageEh(void *this_ptr, u8 chan) {
    (void)this_ptr; (void)chan;
    g_real_unexpected_calls++;
    printf("[fake] REAL sendUnexpectedMessage called!\n");
    return 0;
}

void _ZN10Controller18setNavigationFocusE12NavFocusType(void *this_ptr, i32 focus_type) {
    (void)this_ptr;
    g_real_nav_focus_calls++;
    g_last_nav_focus_type = focus_type;
    printf("[fake] REAL setNavigationFocus type=%d\n", focus_type);
}

void _ZN21CAndroidAutoInterface25appRequestNaviFocusChangeEb(void *this_ptr, u8 enable) {
    (void)this_ptr;
    g_real_app_req_focus_calls++;
    g_last_app_req_focus = enable;
    printf("[fake] REAL appRequestNaviFocusChange enable=%u\n", enable);
}

void _ZN18AudioSinkCallbacks21playbackStartCallbackEi(void *this_ptr, i32 session_id) {
    (void)this_ptr;
    g_real_audio_start_calls++;
    printf("[fake] REAL playbackStartCallback sid=%d\n", session_id);
}

void _ZN18AudioSinkCallbacks20playbackStopCallbackEi(void *this_ptr, i32 session_id) {
    (void)this_ptr;
    g_real_audio_stop_calls++;
    printf("[fake] REAL playbackStopCallback sid=%d\n", session_id);
}

void _ZN18AudioSinkCallbacks21dataAvailableCallbackEiyPhj(
    void *this_ptr, i32 session_id, unsigned long long ts, u8 *data, u32 len)
{
    (void)this_ptr; (void)ts; (void)data; (void)len;
    g_real_audio_data_calls++;
    printf("[fake] REAL dataAvailableCallback sid=%d len=%u\n", session_id, len);
}

void _ZN13MediaSinkBase9ackFramesEij(void *this_ptr, i32 session_id, u32 count) {
    (void)this_ptr;
    g_real_ack_frames_calls++;
    g_last_ack_sid = session_id;
    g_last_ack_cnt = count;
    printf("[fake] REAL ackFrames sid=%d cnt=%u\n", session_id, count);
}

void _ZN10Controller13setAudioFocusE19AudioFocusStateTypeb(void *this_ptr, i32 state, u8 unsol) {
    (void)this_ptr;
    g_real_set_audio_focus_calls++;
    g_last_audio_focus_state = state;
    g_last_audio_focus_unsol = unsol;
    if (g_audio_focus_hist_cnt < 32) {
        g_audio_focus_hist_state[g_audio_focus_hist_cnt] = state;
        g_audio_focus_hist_unsol[g_audio_focus_hist_cnt] = unsol;
        g_audio_focus_hist_cnt++;
    }
    printf("[fake] REAL setAudioFocus state=%d unsol=%u\n", state, unsol);
}

void _ZN16CAndroidAutoMain31handleAudioFocusRequestCallbackE21AudioFocusRequestType(void *this_ptr, i32 req_type) {
    (void)this_ptr;
    g_real_handle_af_req_calls++;
    g_last_af_req_type = req_type;
    printf("[fake] REAL handleAudioFocusRequestCallback req=%d\n", req_type);
}

i32 _ZN27MediaPlaybackStatusEndpoint12routeMessageEhtRK10shared_ptrI8IoBufferE(
    void *this_ptr, u8 chan, u16 msg_id, const void *sp_buf)
{
    (void)this_ptr; (void)chan; (void)msg_id; (void)sp_buf;
    g_real_media_route_calls++;
    return 0;
}

i32 _ZN11InputSource7sendKeyEyjbbj(
    void *this_ptr, unsigned long long ts, u32 keycode, u8 down, u8 longpress, u32 metastate)
{
    (void)this_ptr; (void)ts; (void)keycode; (void)down; (void)longpress; (void)metastate;
    g_real_send_key_calls++;
    return 0;
}

void _ZN21CAndroidAutoInterface14stopProjectionEv(void *this_ptr) {
    (void)this_ptr;
    g_real_stop_proj_calls++;
    printf("[fake] REAL stopProjection()\n");
}

void _ZN21CAndroidAutoInterface16deinitProjectionEv(void *this_ptr) {
    (void)this_ptr;
    g_real_deinit_proj_calls++;
    printf("[fake] REAL deinitProjection()\n");
}

void _ZN16CAndroidAutoMain8shutdownEv(void *this_ptr) {
    (void)this_ptr;
    g_real_aa_main_shutdown_calls++;
    printf("[fake] REAL CAndroidAutoMain::shutdown()\n");
}

void _ZN11GalReceiver8shutdownEv(void *this_ptr) {
    (void)this_ptr;
    g_real_gal_shutdown_calls++;
    printf("[fake] REAL GalReceiver::shutdown()\n");
}

i32 _ZN9VideoSink25addSupportedConfigurationEiiiii(
    void *this_ptr, i32 res, i32 fps, i32 w_margin, i32 h_margin, i32 density)
{
    (void)this_ptr; (void)w_margin; (void)h_margin;
    g_last_video_res = res;
    g_last_video_fps = fps;
    g_last_video_density = density;
    printf("[fake] REAL addSupportedConfiguration res=%d fps=%d density=%d\n", res, fps, density);
    return g_real_add_video_cfg_calls++;
}

int fake_get_real_route_v2_calls(void) { return g_real_route_v2_calls; }
int fake_get_queue_unenc_calls(void) { return g_queue_unenc_calls; }
u8  fake_get_queue_unenc_chan(void) { return g_queue_unenc_chan; }
void *fake_get_queue_unenc_router(void) { return g_queue_unenc_router; }
u32 fake_get_queue_unenc_len(void) { return g_queue_unenc_len; }
const u8 *fake_get_queue_unenc_buf(void) { return g_queue_unenc_buf; }
int fake_get_real_unexpected_calls(void) { return g_real_unexpected_calls; }
int fake_get_real_nav_focus_calls(void) { return g_real_nav_focus_calls; }
i32 fake_get_last_nav_focus_type(void) { return g_last_nav_focus_type; }
int fake_get_real_app_req_focus_calls(void) { return g_real_app_req_focus_calls; }
u8  fake_get_last_app_req_focus(void) { return g_last_app_req_focus; }
int fake_get_real_audio_start_calls(void) { return g_real_audio_start_calls; }
int fake_get_real_audio_stop_calls(void) { return g_real_audio_stop_calls; }
int fake_get_real_audio_data_calls(void) { return g_real_audio_data_calls; }
int fake_get_real_ack_frames_calls(void) { return g_real_ack_frames_calls; }
i32 fake_get_last_ack_sid(void) { return g_last_ack_sid; }
u32 fake_get_last_ack_cnt(void) { return g_last_ack_cnt; }
int fake_get_real_set_audio_focus_calls(void) { return g_real_set_audio_focus_calls; }
i32 fake_get_last_audio_focus_state(void) { return g_last_audio_focus_state; }
u8  fake_get_last_audio_focus_unsol(void) { return g_last_audio_focus_unsol; }
int fake_get_real_handle_af_req_calls(void) { return g_real_handle_af_req_calls; }
i32 fake_get_last_af_req_type(void) { return g_last_af_req_type; }
int fake_get_real_media_route_calls(void) { return g_real_media_route_calls; }
int fake_get_real_send_key_calls(void) { return g_real_send_key_calls; }
int fake_get_real_stop_proj_calls(void) { return g_real_stop_proj_calls; }
int fake_get_real_deinit_proj_calls(void) { return g_real_deinit_proj_calls; }
int fake_get_real_aa_main_shutdown_calls(void) { return g_real_aa_main_shutdown_calls; }
int fake_get_real_gal_shutdown_calls(void) { return g_real_gal_shutdown_calls; }
int fake_get_real_add_video_cfg_calls(void) { return g_real_add_video_cfg_calls; }
i32 fake_get_last_video_res(void) { return g_last_video_res; }
i32 fake_get_last_video_fps(void) { return g_last_video_fps; }
i32 fake_get_last_video_density(void) { return g_last_video_density; }
