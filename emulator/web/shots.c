/* PC build of the simulator: press keys, write what is on the screen.
 *   shots out.ppm [signal=N] [key ...]
 *   shots texts [signal=N] [key ...]     the texts seen after the last key, as JSON lines
 * A key is a button name, or a number of milliseconds to let pass. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "auto_off.h"

void sim_boot(void); void sim_step(int); int sim_key(int); int sim_key_hold(int);
int sim_mode(void); int sim_settings_depth(void); void sim_signal(int);
void sim_text_dump(FILE *f);
void sim_power_held(int); int sim_is_off(void); const unsigned char *sim_frame(void);
void sim_set_theme(int); void sim_set_usb(int); void sim_advance_time(int);
void sim_set_translation(const char *, const char *);

static int is_option(const char *s)
{
    return !strncmp(s, "signal=", 7) || !strncmp(s, "theme=", 6) ||
           !strncmp(s, "usb=", 4) || !strncmp(s, "translate=", 10) ||
           !strncmp(s, "hold=", 5) || !strncmp(s, "auto-off=", 9);
}

int main(int argc, char **argv)
{
    static const char *const names[] = { "", "ch1", "ch2", "move", "select", "trigger", "prm",
        "auto", "save", "menu", "up", "down", "left", "right", "ok", "power" };
    if (argc < 2) { fprintf(stderr, "usage: shots out.ppm [signal=N] [key|ms ...]\n"); return 2; }
    sim_boot();
    int hold_ms = -1;
    for (int a = 2; a < argc; a++) {
        if (!strncmp(argv[a], "signal=", 7)) sim_signal(atoi(argv[a] + 7));
        else if (!strncmp(argv[a], "theme=", 6)) sim_set_theme(atoi(argv[a] + 6));
        else if (!strncmp(argv[a], "usb=", 4)) sim_set_usb(atoi(argv[a] + 4));
        else if (!strncmp(argv[a], "hold=", 5)) hold_ms = atoi(argv[a] + 5);
        else if (!strncmp(argv[a], "translate=", 10)) {
            char *copy = strdup(argv[a] + 10);
            char *sep = copy ? strstr(copy, "=>") : NULL;
            if (!sep) { fprintf(stderr, "translate needs EN=>TR\n"); free(copy); return 2; }
            *sep = '\0';
            sim_set_translation(copy, sep + 2);
            free(copy);
        }
    }
    sim_step(2500);
    for (int a = 2; a < argc; a++) {
        if (!strncmp(argv[a], "auto-off=", 9)) {
            const char *mode = argv[a] + 9;
            if (!strcmp(mode, "warn") || !strcmp(mode, "now") || !strcmp(mode, "paused")) {
                sim_set_usb(!strcmp(mode, "paused"));
                auto_off_set_mins(5);
                sim_advance_time(!strcmp(mode, "warn") ? 270000 : 300000);
                sim_step(150);
            }
            continue;
        }
        if (is_option(argv[a])) continue;
        if (!strcmp(argv[a], "menu_hold")) {
            if (!sim_key_hold(BTN_MENU)) { fprintf(stderr, "key '%s' was not taken\n", argv[a]); return 1; }
            if (!strcmp(argv[1], "texts") && a == argc - 1) { sim_step(50); break; }
            sim_step(150);
            continue;
        }
        if (argv[a][0] >= '0' && argv[a][0] <= '9') { sim_step(atoi(argv[a])); continue; }
        int id = 0;
        for (int i = 1; i <= BTN_POWER; i++) if (!strcmp(argv[a], names[i])) id = i;
        if (!id) { fprintf(stderr, "unknown key '%s'\n", argv[a]); return 2; }
        if (id == BTN_POWER) sim_power_held(1);
        if (!sim_key(id)) { fprintf(stderr, "key '%s' was not taken\n", argv[a]); return 1; }
        const int wait = id == BTN_POWER ? (hold_ms >= 0 ? hold_ms : 5000) : 150;
        if (!strcmp(argv[1], "texts") && a == argc - 1) { sim_step(50); break; }   /* POWER stays held */
        sim_step(wait);
        if (id == BTN_POWER) sim_power_held(0);
    }
    if (!strcmp(argv[1], "texts")) {        /* popups come and go: look often */
        for (int i = 0; i < 20; i++) {
            sim_text_dump(stdout);
            printf("\n");
            sim_step(100);
        }
        return 0;
    }
    sim_step(2000);
    FILE *f = fopen(argv[1], "wb");
    if (!f) { perror(argv[1]); return 1; }
    const unsigned char *p = sim_frame();
    fprintf(f, "P6\n320 240\n255\n");
    for (int i = 0; i < 320 * 240; i++) fwrite(p + i * 4, 1, 3, f);
    fclose(f);
    printf("off=%d mode=%d depth=%d\n", sim_is_off(), sim_mode(), sim_settings_depth());
    return 0;
}
