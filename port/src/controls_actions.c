#include <stddef.h>

#include "controls_actions.h"

static const char *const action_labels[] = {
    "PAUSE", "VIEW", "CAMERA", "LOOK", "COCKPIT", "CLOSE", "STANDARD", NULL, NULL,
    "BRAKE", "BRAKE", "BRAKE", "THRUST", "FIRE", "SECONDARY", "MODE", "ROLL", "SPECIAL",
};

static int same_label(const char *a, const char *b) {
    while (*a != 0 && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

const char *rs64_controls_action_for(const u16 *layout, int count, u16 n64_bit) {
    const char *found = NULL;
    int n = (int)(sizeof(action_labels) / sizeof(action_labels[0]));
    int i;

    if (layout == NULL) {
        return NULL;
    }
    if (count < n) {
        n = count;
    }
    for (i = 0; i < n; i++) {
        if (action_labels[i] == NULL || (layout[i] & n64_bit) == 0) {
            continue;
        }
        if (found != NULL && found != action_labels[i] && !same_label(found, action_labels[i])) {
            return NULL;
        }
        found = action_labels[i];
    }
    return found;
}

#ifndef RS64_CONTROLS_ACTIONS_PURE
#include "controller_settings.h"
extern union ControllerSettings gControllerBindings[4];

const char *rs64_controls_game_action(u16 n64_bit) {
    const u16 *layout = gControllerBindings[0].asArray;
    int any = 0;
    int i;

    for (i = 0; i < CONTROLLER_INPUT_NUM; i++) {
        any |= layout[i] != 0;
    }
    if (!any) {
        return NULL;
    }
    return rs64_controls_action_for(layout, CONTROLLER_INPUT_NUM, n64_bit);
}
#endif
