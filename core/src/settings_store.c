#include "settings_store.h"

#include <stdio.h>
#include <string.h>

void settings_defaults(Settings *s) {
    memset(s, 0, sizeof *s);
    s->volume[0] = s->volume[1] = HB_VOLUME_STEPS;
    s->hud_size = HB_HUD_NORMAL;
    s->screen_mode = HB_SCREEN_DEVICE;   // ultrawide: the whole screen, nothing stretched
    for (int a = 0; a < CC_ACTIONS; a++) s->buttons[a] = a;
}

int settings_load(Settings *s, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[96];
    int v;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, " music = %d", &v) == 1 && v >= 0 && v <= HB_VOLUME_STEPS) s->volume[0] = v;
        if (sscanf(line, " sfx = %d", &v) == 1 && v >= 0 && v <= HB_VOLUME_STEPS) s->volume[1] = v;
        if (sscanf(line, " autopotion = %d", &v) == 1) s->auto_potion = v != 0;
        if (sscanf(line, " itemswitch = %d", &v) == 1 && v >= 0 && v < HB_SWITCH_N) s->item_switch = v;
        if (sscanf(line, " screen = %d", &v) == 1 && v >= 0 && v < HB_SCREEN_N) s->screen_mode = v;
        if (sscanf(line, " hudsize = %d", &v) == 1 && v >= 0 && v < HB_HUD_N) s->hud_size = v;
        if (sscanf(line, " textsize = %d", &v) == 1 && v >= 0 && v < HB_TEXT_N) s->text_size = v;
        int nb[CC_ACTIONS];
        if (sscanf(line, " buttons = %d %d %d %d %d %d", &nb[0], &nb[1], &nb[2], &nb[3], &nb[4], &nb[5]) == CC_ACTIONS) {
            int used = 0, ok = 1;
            for (int a = 0; a < CC_ACTIONS; a++) {
                if (nb[a] < 0 || nb[a] >= CC_ACTIONS) ok = 0;
                else used |= 1 << nb[a];
            }
            // each button once, or the controls page's layout would press two actions at once
            if (ok && used == (1 << CC_ACTIONS) - 1) {
                memcpy(s->buttons, nb, sizeof nb);
                s->has_buttons = 1;
            }
        }
    }
    fclose(f);
    return 1;
}

int settings_save(const Settings *s, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "music = %d\nsfx = %d\nautopotion = %d\nitemswitch = %d\nscreen = %d\nhudsize = %d\ntextsize = %d\n",
            s->volume[0], s->volume[1], s->auto_potion, s->item_switch, s->screen_mode, s->hud_size, s->text_size);
    fprintf(f, "buttons = %d %d %d %d %d %d\n", s->buttons[0], s->buttons[1], s->buttons[2], s->buttons[3],
            s->buttons[4], s->buttons[5]);
    return fclose(f) == 0;
}
