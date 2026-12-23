#ifndef RS64_DRAW_ROOM_H
#define RS64_DRAW_ROOM_H

struct DisplayListBuffer;

struct DisplayListBuffer *rs64_grow_chunks(int count);
int rs64_chunks_grown(void);
int rs64_mesh_room(const void *ground);
int rs64_matrix_room(void);

#endif
