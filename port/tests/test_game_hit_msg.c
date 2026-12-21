#include <stdio.h>

int rs64t_hit_objective(void);
int rs64t_hit_slot_action(void);
int rs64t_hit_radius(void);
int rs64t_hit_anchored(void);
int rs64t_hit_probe(void);
int rs64t_hit_shuttle(void);
int rs64t_hit_devastator(void);
int rs64t_hit_wingman(void);
unsigned long rs64t_query_cue(void);
unsigned long rs64t_query_probe(void);
unsigned long rs64t_answer_end(void);

#include "rs64_test.h"

TEST(hit_messages_hold_pointers) {
    check(rs64t_hit_objective(), "dealDamagetoDatItem's hit message has a pointer at 8");
    check(rs64t_hit_slot_action(), "dispatchSlotAction5IfActive's hit message has a pointer at 8");
    check(rs64t_hit_radius(), "damageNpcsInRadius's hit message has a pointer at 8");
    check(rs64t_hit_anchored(), "the scripted actor hit messages have a pointer at 8");
    check(rs64t_hit_probe(), "the probe droid's hit message has a pointer at 8");
    check(rs64t_hit_shuttle(), "the shuttle's hit message to itself has a pointer at 8");
    check(rs64t_hit_devastator(), "the devastator's kill message has a pointer at 8");
    check(rs64t_hit_wingman(), "the TIE variant's hit message to itself has a pointer at 8");
    check(rs64t_query_probe() >= rs64t_answer_end(), "the craft collision query has room for a building's message 11 health");
    check(rs64t_query_cue() >= rs64t_answer_end(), "the weapon cue owner query has room for a building's message 11 health");
}
