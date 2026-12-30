/* Keep the display loop responsive while the independent probe handles TCP. */
static int connection_test(cam_t *cam, const char *tag, uint64_t start, int bluetooth)
{
    struct projection child;
    const char *args[] = {bluetooth ? "./bss-link" : getenv("MMI_DISK_PROBE") ? "/mnt/mediadisk/mmi-carplay/wlan-probe" : "./wlan-probe", NULL};
    int active = !projection_start(&child, args);
    int page = active ? (bluetooth ? 24 : -1) : 23;
    int drawn = -1;
    uint64_t deadline = aa_mono_us() + (bluetooth ? 60000000ULL : 145000000ULL);
    while (!stopping && aa_mono_us() < deadline) {
        pthread_mutex_lock(&input_mutex);
        int leave = quit;
        if (head != tail && !strcmp(keys[head++ % 32], "back\n")) leave = 1;
        pthread_mutex_unlock(&input_mutex);
        if (cam_poll(cam, (long)((aa_mono_us()-start)/1000), 0) < 0 || cam->up) {
            fbs_cover(1);
            break;
        }
        if (leave || access(tag, F_OK) || fbs_rescued()) break;
        fbs_tick();
        if (active) {
            size_t len;
            int kind = projection_read(&child, &len);
            if (kind == 'm') page = 24;
            else if (kind == 'M') page = 21;
            else if (kind) {
                page = kind == 'H' ? 22 : 23;
                projection_stop(&child);
                active = 0;
                deadline = aa_mono_us() + 15000000ULL;
            }
        }
        if (page != drawn) {
            if (fbs_page(page)) break;
            drawn = page;
        }
        usleep(50000);
    }
    if (active) projection_stop(&child);
    return 0;
}

static int backup_menu(cam_t *cam, char *sd)
{
    uint64_t start = aa_mono_us();
    int page = 0, drawn = -1;
    /* Pages 0..12 also serve the standalone backup card. */
    const int combined = access("combined.tag", F_OK) == 0;
    enum { CARPLAY = 13, ANDROID, CANCEL, INSTALL, NO_IDENTITY, WLAN_TEST = 19, WIRED };
    enum { ADD_CP = 25, REMOVE_CP, ADD_NO, ADD_YES, REMOVE_NO, REMOVE_YES };
    const int bluetooth = !combined && !access("bss-link", X_OK);
    const int manage = combined && !access("manage.tag", F_OK);
    const int wired = manage && access("wlan-probe", X_OK);
    enum { KEEP = 22, START_INSTALLED, REINSTALL };
    const int installed = wired && !access("installed.tag", F_OK);
    const int action = wired || access("installed.tag", F_OK) ? ADD_CP : REMOVE_CP;
    char tag[512];
    if (strlen(sd) > 450) return 1;
    snprintf(tag, sizeof tag, "%s/fs0-backup.tag", sd);
    if (wired && !access("result.tag", F_OK)) {
        page = !access("failed.tag", F_OK) ? 21 : 19;
        if (fbs_page(page)) return 1;
        while (!stopping && aa_mono_us()-start < 7000000ULL) {
            if (cam_poll(cam, (long)((aa_mono_us()-start)/1000), 0) < 0 || cam->up) {
                fbs_cover(1);
                break;
            }
            if (access(tag,F_OK) || fbs_rescued()) break;
            fbs_tick();
            usleep(50000);
        }
        return 0;
    }
    for (;;) {
        const char *key = NULL;
        int leave;
        uint64_t now = aa_mono_us();
        pthread_mutex_lock(&input_mutex);
        leave = quit;
        if (head != tail) key = keys[head++ % 32];
        pthread_mutex_unlock(&input_mutex);
        if (cam_poll(cam, (long)((now-start)/1000), 0) < 0 || cam->up) {
            fbs_cover(1);
            return 0;
        }
        if (leave || stopping || fbs_rescued() || access(tag, F_OK)
            || (key && !strcmp(key, "back\n")) || now-start >= 60000000ULL)
            return 0;
        fbs_tick();
        if (key && drawn >= 0) {
            if (!strcmp(key, "ok\n")) {
                if (!page) return 0;
                /* Return to the launcher so the menu releases its framebuffer
                 * and input reader before either program takes ownership. */
                if (bluetooth && page == 1) return connection_test(cam, tag, start, 1);
                if (combined && page == WLAN_TEST) return connection_test(cam, tag, start, 0);
                if (combined && page == CARPLAY && !access("wlan-probe", X_OK)) {
                    page = WLAN_TEST;
                } else if (!wired && combined && (page == CARPLAY || page == WIRED)) {
                    if (!access("identity.tag", F_OK)) return 20;
                    page = NO_IDENTITY;
                } else if (installed && page == action) page = KEEP;
                else if (installed && page == KEEP) page = 0;
                else if (installed && page == START_INSTALLED) return 25;
                else if (installed && page == REINSTALL) page = ADD_NO;
                else if (manage && page == action) page = action == ADD_CP ? ADD_NO : REMOVE_NO;
                else if (manage && page == ADD_YES) {
                    if (wired && access("identity.tag", F_OK)) page = NO_IDENTITY;
                    else return 23;
                }
                else if (manage && page == REMOVE_YES) return 24;
                else if (manage && (page == ADD_NO || page == REMOVE_NO)) page = wired ? 0 : WLAN_TEST;
                else if (combined && page == ANDROID) page = CANCEL;
                else if (combined && page == INSTALL) return 21;
                else if (page == CANCEL || page == NO_IDENTITY) page = 0;
                else if (page == 1) return 22;
            } else {
                int right = !strcmp(key, "right\n");
                if (!combined) page = right;
                else if (installed && page >= KEEP && page <= REINSTALL) {
                    if (right && page < REINSTALL) ++page;
                    if (!right && page > KEEP) --page;
                }
                else if (page == WLAN_TEST) page = right ? WIRED : WLAN_TEST;
                else if (page == WIRED) page = right ? (manage ? action : WIRED) : WLAN_TEST;
                else if (wired && page == action) page = right ? ANDROID : 1;
                else if (wired && page == 1 && right) page = action;
                else if (wired && page == ANDROID && !right) page = action;
                else if (manage && page == action) page = right ? action : WIRED;
                else if (manage && (page == ADD_NO || page == ADD_YES)) page = right ? ADD_YES : ADD_NO;
                else if (manage && (page == REMOVE_NO || page == REMOVE_YES)) page = right ? REMOVE_YES : REMOVE_NO;
                else if (page == CANCEL || page == INSTALL) page = right ? INSTALL : CANCEL;
                else if (page != NO_IDENTITY) {
                    if (right) page = page == 0 ? 1 : page == 1 ? CARPLAY : ANDROID;
                    else page = page == ANDROID ? CARPLAY : page == CARPLAY ? 1 : 0;
                }
            }
        }
        if (page != drawn) {
            int display = page;
            if (manage && (page == WLAN_TEST || page == WIRED))
                display = (action == ADD_CP ? 31 : 33) + page - WLAN_TEST;
            if (fbs_page(display)) return 1;
            drawn = page;
        }
        usleep(50000);
    }
}
