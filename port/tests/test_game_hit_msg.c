#include <stdio.h>

unsigned long rs64t_query_cue(void);
unsigned long rs64t_query_probe(void);
unsigned long rs64t_answer_end(void);

#include "rs64_test.h"

TEST(hit_messages_hold_pointers) {
    check(rs64t_query_probe() >= rs64t_answer_end(), "the craft collision query has room for a building's message 11 health");
    check(rs64t_query_cue() >= rs64t_answer_end(), "the weapon cue owner query has room for a building's message 11 health");
}

unsigned char rs64t_dropped_bomb_kind(int kind);
void rs64t_bomb_blast(const float at[3], float radius, unsigned short strength, const float where[2][3], int hurt[2]);

TEST(bombs_know_whose_they_are) {
    checkf(rs64t_dropped_bomb_kind(8) == 8, "a player's bomb has kind %d, want 8", rs64t_dropped_bomb_kind(8));
    checkf(rs64t_dropped_bomb_kind(9) == 9, "a TIE bomb has kind %d, want 9", rs64t_dropped_bomb_kind(9));
}

TEST(bomb_blast_hurts_what_is_near_the_bomb) {
    const float at[3] = { 40.0f, 5.0f, 60.0f };
    const float where[2][3] = { { 41.0f, 5.0f, 60.0f }, { 0.0f, 0.0f, 0.0f } };
    int hurt[2] = { 0, 0 };

    rs64t_bomb_blast(at, 4.0f, 100, where, hurt);
    checkf(hurt[0] == 86, "a target 1 unit from a blast of radius 4 and strength 100 takes %d, want 86", hurt[0]);
    checkf(hurt[1] == 0, "a target far from the blast takes %d, want 0", hurt[1]);
}
