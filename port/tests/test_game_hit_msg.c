#include <stdio.h>

unsigned long rs64t_query_cue(void);
unsigned long rs64t_query_probe(void);
unsigned long rs64t_answer_end(void);

#include "rs64_test.h"

TEST(hit_messages_hold_pointers) {
    check(rs64t_query_probe() >= rs64t_answer_end(), "the craft collision query has room for a building's message 11 health");
    check(rs64t_query_cue() >= rs64t_answer_end(), "the weapon cue owner query has room for a building's message 11 health");
}
