#include "main/voice_pool.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct SpeechStream, dmaRead, struct SpeechStreamDecoder, dmaRead);
RS64_SAME_FIELD(struct SpeechStream, srcAddr, struct SpeechStreamDecoder, srcAddr);
RS64_SAME_FIELD(struct SpeechStream, pcmRing, struct SpeechStreamDecoder, pcmRing);
RS64_SAME_FIELD(struct SpeechStream, pcmRingSamples, struct SpeechStreamDecoder, pcmRingSamples);
RS64_SAME_FIELD(struct SpeechStream, framesLeft, struct SpeechStreamDecoder, framesLeft);
RS64_SAME_FIELD(struct SpeechStream, unk11A2, struct SpeechStreamDecoder, unk11A2);
RS64_SAME_FIELD(struct SpeechStream, dmaWordsLeft, struct SpeechStreamDecoder, dmaWordsLeft);
RS64_SAME_FIELD(struct SpeechStream, tailSamplesLeft, struct SpeechStreamDecoder, tailSamplesLeft);
RS64_SAME_FIELD(struct SpeechStream, dmaQueue, struct SpeechStreamDecoder, dmaQueue);
RS64_SAME_FIELD(struct SpeechStream, dmaMsg, struct SpeechStreamDecoder, dmaMsg);
RS64_SAME_FIELD(struct SpeechStream, bitPos, struct SpeechStreamDecoder, bitPos);
RS64_SAME_FIELD(struct SpeechStream, decodeByteOffset, struct SpeechStreamDecoder, decodeByteOffset);
RS64_SAME_FIELD(struct SpeechStream, fetchByteOffset, struct SpeechStreamDecoder, fetchByteOffset);
RS64_SAME_FIELD(struct SpeechStream, samplesConsumed, struct SpeechStreamDecoder, samplesConsumed);
RS64_SAME_FIELD(struct SpeechStream, samplesDecoded, struct SpeechStreamDecoder, samplesDecoded);
RS64_SAME_FIELD(struct SpeechStream, dmaPending, struct SpeechStreamDecoder, dmaPending);
RS64_SAME_FIELD(struct SpeechStream, decodeState, struct SpeechStreamDecoder, decodeState);
RS64_SAME_FIELD(struct SpeechStream, decodeBudget, struct SpeechStreamDecoder, decodeBudget);
