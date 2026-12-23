# string_utils

## Port from build-check

`rs_strcasecmp` (63) matches. Took their `u8`-argument lower-case inline (named `lowerChar` here) and their loop with
`return 0` inside it. The old `#if 0 ... #else` draft is gone. Reusing the existing `asciiToLower` helper scores 26 and
also breaks the file size, so both helpers stay. No header changes.
