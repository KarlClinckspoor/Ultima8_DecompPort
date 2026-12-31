/* video.h: a replay filmed (video.c) */
#ifndef PORT_VIDEO_H
#define PORT_VIDEO_H

int video_open(const char *path);       /* before the game starts; 0, or -1 with the reason on stderr */
const char *video_sound(void);          /* the WAV the sound goes to meanwhile, NULL when not filming */
void video_clock(void);                 /* the game has read the replayed clock */

#endif
