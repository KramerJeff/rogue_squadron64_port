#ifndef RS64_OVERLAY_STATE_VIEW_H
#define RS64_OVERLAY_STATE_VIEW_H

extern int menuCounter;
extern char menuName[8];
extern int menuBss;
extern int menuArray[64];
int *menuStaticBssAt(void);
float *menuStaticDataAt(void);
int *menuStaticLocal(void);

extern int missionCounter;
extern int missionBss;

#endif
