#ifndef RS64_LAYOUT_CHECK_H
#define RS64_LAYOUT_CHECK_H

#define RS64_SAME_PLACE(A, a, B, b)                                                                                   \
    _Static_assert(__builtin_offsetof(A, a) == __builtin_offsetof(B, b),                                              \
                   #A "." #a " and " #B "." #b " are not at the same place")

#define RS64_SAME_FIELD(A, a, B, b)                                                                                   \
    _Static_assert(__builtin_offsetof(A, a) == __builtin_offsetof(B, b) && sizeof(((A *)0)->a) == sizeof(((B *)0)->b), \
                   #A "." #a " and " #B "." #b " are not the same place and size")

#define RS64_PLACE_INSIDE(A, a, skip, B, b)                                                                           \
    _Static_assert(__builtin_offsetof(A, a) + (skip) == __builtin_offsetof(B, b),                                     \
                   #B "." #b " is not " #skip " bytes into " #A "." #a)

#define RS64_AT(A, a, place)                                                                                          \
    _Static_assert(__builtin_offsetof(A, a) == (place), #A "." #a " is not at " #place)

#endif
