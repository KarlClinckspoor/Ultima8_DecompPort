// Miles AIL calls: XMIDI driver DLL (AILXMI) and AIL16 timer services.
#ifndef AIL_H
#define AIL_H
#include "PORTCPP.H"

typedef uint16 HSEQUENCE;

#ifdef __cplusplus
extern "C" {
#endif

void AIL_startup(void);
void AIL_shutdown(char *signoff_msg);
void pascal XMI_SERVE_DRIVER(void);
void *XMI_describe_driver(void);
int16 XMI_detect_device(uint16 io_addr, uint16 irq, uint16 dma, uint16 drq);
void XMI_init_driver(uint16 io_addr, uint16 irq, uint16 dma, uint16 drq);
void XMI_shutdown_driver(char *signoff_msg);
int16 XMI_state_table_size(void);
uint16 XMI_default_timbre_cache_size(void);
void XMI_define_timbre_cache(void *cache_addr, uint16 cache_size);
void XMI_install_timbre(int16 bank, int16 patch, void *src_addr);
HSEQUENCE XMI_register_sequence(void *form_xmid, uint16 sequence_num, void *state_table, void *controller_table);
void XMI_release_sequence_handle(HSEQUENCE sequence);
uint16 XMI_timbre_request(HSEQUENCE sequence);
void XMI_start_sequence(HSEQUENCE sequence);
void XMI_stop_sequence(HSEQUENCE sequence);
void XMI_resume_sequence(HSEQUENCE sequence);
uint16 XMI_sequence_status(HSEQUENCE sequence);
void XMI_set_relative_volume(HSEQUENCE sequence, uint16 percent, uint16 milliseconds);
void XMI_set_relative_tempo(HSEQUENCE sequence, uint16 percent, uint16 milliseconds);
int16 XMI_measure_count(HSEQUENCE sequence);
int16 XMI_branch_index(HSEQUENCE sequence, uint16 marker);

#ifdef __cplusplus
}
#endif

#endif
