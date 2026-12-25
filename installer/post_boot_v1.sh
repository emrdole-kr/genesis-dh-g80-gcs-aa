#!/bin/sh
# Genesis DH -> G80 2018 GCS Release v1.1 Detached Post-Boot Service
# Runs asynchronously after rc.sysinit hands off to init [5] / uxlaunch / rc.local.

trap '' HUP TERM INT

PATH=/sbin:/usr/sbin:/bin:/usr/bin:/app/bin
export PATH

OV="/usr_data/dh_gcs_v1"

klog() {
    echo "dh_gcs_v1_post: $1" > /dev/kmsg 2>/dev/null || true
}

# 1. Start mdnsd (loopback up first)
ifconfig lo 127.0.0.1 up 2>/dev/null || true
mkdir -p /var/run 2>/dev/null || true
if [ -x "$OV/g80_src/usr_sbin/mdnsd" ] && ! pidof mdnsd >/dev/null 2>&1; then
    "$OV/g80_src/usr_sbin/mdnsd" </dev/null >/dev/null 2>&1 &
fi

# 2. If /navi wasn't ready during rc.sysinit, retry bind-mounting AppNavi wrapper for up to 15s
if [ -x "$OV/AppNavi.wrap" ] || [ -x "$OV/APPNAVI" ]; then
    t=0
    while [ "$t" -lt 15 ]; do
        if grep -q " /navi/Bin/AppNavi " /proc/mounts 2>/dev/null || \
           grep -q " /navi/BIN/APPNAVI " /proc/mounts 2>/dev/null; then
            break
        fi
        if [ -f /navi/Bin/AppNavi ]; then
            if [ -x "$OV/AppNavi.wrap" ] && [ -x "$OV/navi_real/AppNavi" ] && [ -f "$OV/app/lib/libnavi_tbt_guard.so" ]; then
                mount --bind "$OV/AppNavi.wrap" /navi/Bin/AppNavi 2>/dev/null && break
            elif [ -x "$OV/APPNAVI" ]; then
                mount --bind "$OV/APPNAVI" /navi/Bin/AppNavi 2>/dev/null && break
            fi
        fi
        sleep 1
        t=$((t + 1))
    done
fi

# 3. Wait until rc.local (amixer unmute) + uxlaunch + UI apps have settled (~20s)
sleep 20

# Start continuous low-CPU ALSA main_mixer (hw:0,1) silence keepalive (prevents AA spark noise)
if command -v aplay >/dev/null 2>&1; then
    if [ ! -f /tmp/dh_alsa_keepalive.pid ] || ! kill -0 $(cat /tmp/dh_alsa_keepalive.pid 2>/dev/null) 2>/dev/null; then
        (
            echo $$ > /tmp/dh_alsa_keepalive.pid
            while true; do
                nice -n 10 aplay -q -D main_mixer -t raw -f S16_LE -r 48000 -c 2 -B 320000 /dev/zero >/dev/null 2>&1
                sleep 2
            done
        ) </dev/null >/dev/null 2>&1 &
    fi
fi

# Pass 1: Equal foreground priority (-5) so AppProjection does NOT starve AppNavi or Xorg
boost_prio() {
    for p in $(pidof AppProjection 2>/dev/null) \
             $(pidof AppNavi 2>/dev/null) \
             $(pidof APPNAVI 2>/dev/null) \
             $(pidof Xorg 2>/dev/null) \
             $(pidof dhavn_wm 2>/dev/null) \
             $(pidof UIStateManagerDaemon 2>/dev/null); do
        renice -n -5 "$p" 2>/dev/null || renice -5 "$p" 2>/dev/null || true
    done
}
boost_prio

# 4. Wait until ~35s post-boot for Watchdog Health Check + Pass 2 renice
sleep 15
boost_prio

UISH_PID=$(pidof UIStateManagerDaemon 2>/dev/null)
WM_PID=$(pidof dhavn_wm 2>/dev/null)
if [ -n "$UISH_PID" ] && [ -n "$WM_PID" ]; then
    echo "0" > "$OV/.boot_fail_count" 2>/dev/null || true
    sync
    echo "OK $(date) UISH=$UISH_PID WM=$WM_PID" > /tmp/dh_gcs_v1_boot_ok 2>/dev/null || true
    klog "Boot health OK (UISH=$UISH_PID WM=$WM_PID); watchdog counter reset to 0."
else
    klog "WARNING: UISH=[$UISH_PID] WM=[$WM_PID] not alive at +35s; watchdog counter kept."
fi

# 5. Optional Diagnostic Snapshot ONLY when user explicitly places GCS_DIAG marker on SD card
if [ -e /navi/GCS_DIAG ] || [ -e /navi/GCS_DIAG.txt ] || [ -e /navi/gcs_diag ]; then
    if mount -n -o remount,rw /navi 2>/dev/null || mount -o remount,rw /navi 2>/dev/null; then
        mkdir -p /navi/proj_logs 2>/dev/null || true
        {
            echo "=== DH->G80 2018 GCS Release v1.1 Cold Boot Diag ==="
            echo "Date: $(date)"
            echo "Watchdog count: $(cat "$OV/.boot_fail_count" 2>/dev/null)"
            echo "--- /etc/version.txt ---"
            cat /etc/version.txt 2>&1
            echo "--- /dev/fb* & /dev/dri/* & /etc/X11/xorg.conf* ---"
            ls -la /dev/fb* /dev/dri/* /etc/X11/xorg.conf* /etc/X11/xorg.conf.d/xorg.conf* 2>&1
            echo "--- FreezeFB setting active ---"
            grep -iE "FreezeFB|Quickboot|Seamless" /etc/X11/xorg.conf /etc/X11/xorg.conf.d/xorg.conf 2>&1
            echo "--- mounts (overlay) ---"
            grep -E "dh_gcs_v1| /app | /navi|xorg" /proc/mounts 2>&1
            echo "--- ps (UI & Projection) ---"
            ps -eo pid,ni,pcpu,pmem,comm | grep -E "UIState|AppNavi|Project|iAP2|dhavn_wm|AppHome|AppSet|AppStand|AppCam|micom|aplay|mdnsd" | grep -v grep
            echo "--- v1.1 bridge/guard MD5 ---"
            md5sum /app/bin/.real/AppProjection /app/lib/libaa_hud_bridge.so /app/lib/libnavi_tbt_guard.so "$OV/navi_real/AppNavi" 2>&1
            echo "--- /tmp/aa_hud_bridge.log (head 25) ---"
            head -n 25 /tmp/aa_hud_bridge.log 2>&1
            echo "--- /tmp/navi_tbt_guard.log (head 25) ---"
            head -n 25 /tmp/navi_tbt_guard.log 2>&1
            echo "--- AppStandBy / AppCamera boot log tail ---"
            grep -E "AppStandBy|AppCamera|bDH18MY|DH18MY|Logo|logo|standbyLogo|FreezeFB" /log_data/log/log.log 2>/dev/null | tail -n 60
        } > /navi/proj_logs/v1_cold_boot_diag.txt 2>&1
        sync
        mount -n -o remount,ro /navi 2>/dev/null || mount -o remount,ro /navi 2>/dev/null || true
    fi
fi

exit 0
