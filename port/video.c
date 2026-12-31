/* video.c: --video FILE, a replay as a film with its sound, through ffmpeg (U8PORT_FFMPEG, or ffmpeg on
   PATH), as Ultima VI's port and the Worlds of Ultima's have it. docs/RECORDING.md says how it is used.

   Under a replay the sound's time moves with the replayed clock (Exhume's sound/ail.c), and
   --audio-wav's file holds a sample for each 44100th of it. So a picture for each 30th of that same
   time goes with the sound however fast the replay runs, and a recording always gives the same film.
   The pictures go down a pipe to FILE.video.mp4 and the sound to FILE.audio.wav; at the end ffmpeg
   joins them in FILE.

   It only reads the screen: what the game does is the same with it as without. */
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port.h"
#include "video.h"
#include "sound/audio.h"

#define RATE 30u
#define W 640                           /* the film's size: the game's pictures doubled, a text screen as it is */
#define H 400

uint64_t ail_now_us(void);

static FILE *pipe_;
static char out_path[1024], pictures[1100], sound[1100];
static uint64_t frames;

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#define PIPE_MODE "wb"
#define QUOTE "\""                      /* cmd /c drops the first and the last quote of the line: one more pair */
#else
#define PIPE_MODE "w"
#define QUOTE ""
#endif

static const char *ffmpeg(void)
{
    const char *f = getenv("U8PORT_FFMPEG");
    return f && *f ? f : "ffmpeg";
}

const char *video_sound(void) { return pipe_ ? sound : NULL; }

/* the screen as it is now, put in the film's size */
static int write_frame(void)
{
    static uint8_t pix[720 * 480], rgb6[768], rgb[W * H * 3];
    uint8_t *to = rgb;
    int w = 0, h = 0, x, y;

    vga_scanout_now(pix, &w, &h, rgb6);
    if (w <= 0 || h <= 0) return -1;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            const uint8_t *c = rgb6 + 3 * pix[y * h / H * w + x * w / W];
            int k;
            for (k = 0; k < 3; k++) *to++ = (uint8_t)(c[k] << 2 | c[k] >> 4);
        }
    return fwrite(rgb, sizeof rgb, 1, pipe_) == 1 ? 0 : -1;
}

void video_clock(void)
{
    if (!pipe_) return;
    while (frames * 1000000u <= ail_now_us() * RATE) {
        if (write_frame()) {
            fprintf(stderr, "u8port: --video: ffmpeg takes no more pictures\n");
            pclose(pipe_);
            pipe_ = NULL;
            return;
        }
        frames++;
    }
}

/* at exit, when the sound's file is whole: audio.c's own handler is registered later, so it has run */
static void finish(void)
{
    char cmd[4600];

    if (!pipe_) return;
    if (pclose(pipe_) == 0) {
        snprintf(cmd, sizeof cmd, QUOTE "\"%s\" -y -loglevel error -i \"%s\" -i \"%s\" -c:v copy -c:a aac -b:a 128k"
                 " -movflags +faststart \"%s\"" QUOTE, ffmpeg(), pictures, sound, out_path);
        if (system(cmd) == 0) {
            remove(pictures);
            remove(sound);
            pipe_ = NULL;
            return;
        }
    }
    pipe_ = NULL;
    fprintf(stderr, "u8port: --video: ffmpeg could not make %s from %s and %s\n", out_path, pictures, sound);
}

int video_open(const char *path)
{
    char cmd[3000];
    FILE *f;

    if (strlen(path) >= sizeof out_path || strchr(path, '"')) {
        fprintf(stderr, "u8port: --video: not a name for a file: %s\n", path);
        return -1;
    }
    /* the working folder is the home's by the time the sound's file is opened */
#ifdef _WIN32
    if (!_fullpath(out_path, path, sizeof out_path)) return -1;
#else
    if (path[0] == '/') snprintf(out_path, sizeof out_path, "%s", path);
    else {
        char *here = realpath(".", NULL);
        int n = snprintf(out_path, sizeof out_path, "%s/%s", here ? here : ".", path);
        free(here);
        if (n >= (int)sizeof out_path) {
            fprintf(stderr, "u8port: --video: the file's name is too long\n");
            return -1;
        }
    }
    signal(SIGPIPE, SIG_IGN);           /* an ffmpeg that ends early is a write that fails */
#endif
    snprintf(pictures, sizeof pictures, "%s.video.mp4", out_path);
    snprintf(sound, sizeof sound, "%s.audio.wav", out_path);
    f = fopen(sound, "wb");
    if (!f) {
        fprintf(stderr, "u8port: --video: cannot write %s: %s\n", sound, strerror(errno));
        return -1;
    }
    fclose(f);
    snprintf(cmd, sizeof cmd, QUOTE "\"%s\" -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %u -i -"
             " -c:v libx264 -preset veryfast -crf 20 -pix_fmt yuv420p \"%s\"" QUOTE, ffmpeg(), W, H, RATE, pictures);
    pipe_ = popen(cmd, PIPE_MODE);
    if (!pipe_) {
        fprintf(stderr, "u8port: --video: cannot run ffmpeg (U8PORT_FFMPEG)\n");
        return -1;
    }
    atexit(finish);
    return 0;
}
