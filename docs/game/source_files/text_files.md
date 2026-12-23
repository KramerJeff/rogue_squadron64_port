
## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `loadTxtFile` (120): matched, old draft removed. What the draft lacked: both rs_malloc results are assigned inside
  the setupAssetDma argument list, the first store goes through `*(void **)&languageData.offsets` (storing through
  `languageData.data` scores 8), `size` is reused as the XOR loop counter, and the XOR uses a temporary `c`.

## Legitimacy fixes

`getVoiceTxtStringPtr` takes the (unread) text id its caller passes. Object match.
