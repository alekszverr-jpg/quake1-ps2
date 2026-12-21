#ifndef PS2_VISUAL_TEST_H
#define PS2_VISUAL_TEST_H

#ifdef PS2_VISUAL_TEST
#ifdef PS2_DEMO2_THROUGHPUT
void PS2_Demo2Finish(int frames, float seconds);
void PS2_Demo2WorldWalk(void);
#endif
int PS2_VisualFrame(void);
void PS2_VisualTintSubmitted(void);
void PS2_VisualCapture(unsigned address, unsigned width, unsigned height, unsigned format);
#endif

#endif
