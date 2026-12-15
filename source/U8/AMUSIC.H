#ifndef AMUSIC_H
#define AMUSIC_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "CINTLIST.H"
#include "FASTFLEX.H"
#include "AIL.H"

// What XMI_describe_driver points to.
struct drvr_desc
{
	uint16 min_API_version;
	uint16 drvr_type;
	char data_suffix[4];
	void *dev_name_table;
	int16 default_IO;
	int16 default_IRQ;
	int16 default_DMA;
	int16 default_DRQ;
	int16 service_rate;
	uint16 display_size;
};

// One playing XMIDI sequence.
class current_type
{
public:
	int16 measure;
	int16 restart;
	int16 file;
	int16 handle;
	char *st_ptr;
	int16 active;
};

// One music file listed in the .NIM file.
class file_info_type
{
public:
	char name[80];
	char *data;
	char tune;
	char pad_55;
	int16 loop_measures;
	int16 restart_measure;
};

// What each tune key is bound to.
class key_type
{
public:
	int16 file;
	int16 is_tune;
	int16 used;
	int16 pad_6[3];
};

class Music
{
public:
	static char skip_blanks(BaseFile *);
	static void skip_to_eol(BaseFile *);
	static int16 read_to_white(BaseFile *, char *);
	static int16 load_timbres(file_info_type *, int16, unsigned char *, unsigned char *);
	static int16 first_section(file_info_type *);
	static char *second_section(void);
	static int16 third_section(void);
	static int16 do_data_line(BaseFile *, int16, int16 (*)[100]);
	static int16 fourth_section(file_info_type *, int16);
	static int16 fifth_section(file_info_type *, int16);
	static char *do_files(file_info_type *, short *, char *);
	static char *load_global_timbre(uint16, uint16);
	static void Music_halt(char *, int16, int16, char *);
	static int16 init(char *, int16, int16, int16, int16);
	static int16 play(int16);
	static int16 resume(void);
	static int16 pause(void);
	static void stop(void);
	static int16 xwait_for_eom(current_type *);
	static int16 end_measure(current_type);
	static int16 do_normal(int16);
	static int16 init_AIL(int32 *);
	static void music_hook(void);
	static void slow_stop(void);
	static int16 pushQueue(int16);
	static void Music_Timer(void);
	static void Music_Timer2(void);
	static int16 update_music(void);
	static void deinit(void);
	static void reset(void);
	static int16 status(void);
	static void volume(int16, int16);
	static char *Activate_Music_File(int16);
	static void SpeedHack(current_type *);
	static int16 speedhack;
	static int16 music_volume;
	static char *Music_Buffer[2];
	static Index *Music_Index_Ptr;
	static int16 last_read[2];
	static unsigned char hdriver[2];
	static int32 state_table_size;
	static int16 old_measure;
	static int16 new_measure;
	static int16 (*trans_table)[100];
	static int16 (*table_table)[256];
	static int16 desired_tune;
	static int16 current_tune;
	static int16 initialized;
	static int16 hooked;
	static short num_ms;
	static int16 music_status;
	static int16 ref_meas;
	static int16 music_play_state;
	static int16 music_stop_state;
	static int16 slow_stop_state;
	static int16 mpu_401_device;
	static int16 auto_detect;
	static int16 music_dma;
	static int16 music_irq;
	static int16 music_drq;
	static int16 music_port;
	static char music_branch[256];
	static FastFlex Music_Flex;
	static Index Music_Index;
	static char *trans_file_ptr;
	static int16 play_queue;
	static file_info_type *ms_files;
	static key_type *key_array;
	static current_type current_ms;
	static current_type current_other;
	static current_type *current_temp;
	static current_type a_seq;
};

class MusicProcess : public ProcessRealTime
{
public:
	MusicProcess(short);
	virtual void process(void);
	virtual void freeMemory(void);
	virtual void interruptHandler(uint32, uint32);
};

void musicVolume(int16, int16);
void musicPlay(int16);
void musicDeinit(void);
void musicStatus(void);
void musicPause(void);
void musicResume(void);
void musicStop(void);
void musicSlowStop(void);
void musicReset(void);
void stackPlay(int16);
void musicInit(char *, int16, int16, int16, int16);

extern void *TheMusicProcess;

#endif
