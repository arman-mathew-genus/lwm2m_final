/***************************************************************************//**
* @file app_init.c
* @brief Application init
*******************************************************************************
* # License
* <b>Copyright 2021 Silicon Laboratories Inc. www.silabs.com</b>
*******************************************************************************
*
* SPDX-License-Identifier: Zlib
*
* The licensor of this software is Silicon Laboratories Inc.
*
* This software is provided 'as-is', without any express or implied
* warranty. In no event will the authors be held liable for any damages
* arising from the use of this software.
*
* Permission is granted to anyone to use this software for any purpose,
* including commercial applications, and to alter it and redistribute it
* freely, subject to the following restrictions:
*
* 1. The origin of this software must not be misrepresented; you must not
*    claim that you wrote the original software. If you use this software
*    in a product, an acknowledgment in the product documentation would be
*    appreciated but is not required.
* 2. Altered source versions must be plainly marked as such, and must not be
*    misrepresented as being the original software.
* 3. This notice may not be removed or altered from any source distribution.
*
*******************************************************************************
*
* EXPERIMENTAL QUALITY
* This code has not been formally tested and is provided as-is.  It is not suitable for production environments.
* This code will not be maintained.
*
******************************************************************************/
// -----------------------------------------------------------------------------
//                                   Includes
// -----------------------------------------------------------------------------
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "sl_hal_sysrtc.h"
#include "sl_main_init.h"
#include "cmsis_os2.h"
#include "sl_cmsis_os2_common.h"
#include "sl_memory_manager.h"
//#include "sl_wisun_app_core.h"
#include "sl_iostream_handles.h"
#include "sli_iostream_uart.h"
#include "app.h"
#include "sl_wisun_api.h"
#include "sl_wisun_regdb.h"
#include "sl_wisun_trace_util.h"
#include "sl_component_catalog.h"
#ifdef SL_CATALOG_POWER_MANAGER_PRESENT
  #include "sl_power_manager.h"
#endif

#define printf(args...)   do {} while(0)// uncomment it for all printf disable 
#ifdef    SL_CATALOG_WISUN_COAP_PRESENT
  #include "app_coap.h"
#endif

#if __has_include("sl_wisun_crash_handler.h")
  #include "sl_wisun_crash_handler.h"
#endif

#if __has_include("app_action_scheduler.h")
    #include "app_action_scheduler.h"
#endif

#if __has_include("sl_wisun_ota_dfu.h")
  #include "sl_wisun_ota_dfu.h"
#endif

// #if __has_include("sl_mx25_flash_shutdown.h")//8KB
//   #include "sl_mx25_flash_shutdown.h"
// #endif

#if __has_include("btl_interface.h")
  #include "btl_interface.h"
#endif

// -----------------------------------------------------------------------------
//                              Macros and Typedefs
// -----------------------------------------------------------------------------
#define APP_STACK_SIZE_BYTES   (5*2048UL)
#ifndef METER_TRIGGER_H
#define METER_TRIGGER_H

#include <stdbool.h>
#include "em_cmu.h"
#include "em_gpio.h"
#include "em_core.h"
#include "gpiointerrupt.h"

#ifdef __cplusplus
extern "C" {
#endif
extern uint16_t lfn_coap_post_msg_id ;

#define METER_DEBOUNCE_MS    40U
#define METER_TRANSFER_TIMEOUT_MS 60000U //sec
#define METER_TRANSFER_COMPLETE_FLAG (1UL << 1)

extern void meter_trigger_init(void);   // semaphore + GPIO interrupt
extern void meter_task_start(void);     // creates the meter thread
uint32_t meter_get_raw_count(void);  
uint32_t meter_get_valid_count(void);

static volatile uint32_t meter_raw_count = 0;
static volatile uint32_t meter_valid_count = 0;
static volatile bool meter_transfer_window_active = false;
static osSemaphoreId_t   meter_trigger_sem = NULL;
static osThreadId_t      meter_thread_id = NULL;
#endif /* METER_TRIGGER_H */




//TRIGGER COMPONENT ADDED FOR DEBUG 
#define METER_TRIGGER_PORT       gpioPortB // currently trigger tested with this GPIO final need to change //PC07
#define METER_TRIGGER_PIN        0U/*
 * Meter trigger input
 *
 * Meter:
 *     HIGH -> LOW pulse
 *
 * enable  FALLING EDGE.// need to check final weather its falling 0r rising 
 */






static uint8_t qlw_status = 0;
static volatile bool OTA_Firmware_upgrade_started_f = false;

static bool app_is_ota_firmware_update_active(void)
{
#if __has_include("sl_wisun_ota_dfu.h")
  const bool started = sl_wisun_ota_dfu_get_fw_update_status_flag(SL_WISUN_OTA_DFU_STATUS_FW_UPDATE_STARTED);
  const bool downloaded = sl_wisun_ota_dfu_get_fw_update_status_flag(SL_WISUN_OTA_DFU_STATUS_FW_DOWNLOADED);
  const bool verified = sl_wisun_ota_dfu_get_fw_update_status_flag(SL_WISUN_OTA_DFU_STATUS_FW_VERIFIED);
  const bool set = sl_wisun_ota_dfu_get_fw_update_status_flag(SL_WISUN_OTA_DFU_STATUS_FW_SET);
  const bool stopped = sl_wisun_ota_dfu_get_fw_update_status_flag(SL_WISUN_OTA_DFU_STATUS_FW_UPDATE_STOPPED);
  const bool download_error = sl_wisun_ota_dfu_get_fw_update_status_flag(SL_WISUN_OTA_DFU_STATUS_FW_DOWNLOAD_ERROR);
  const bool verify_error = sl_wisun_ota_dfu_get_fw_update_status_flag(SL_WISUN_OTA_DFU_STATUS_FW_VERIFY_ERROR);
  const bool set_error = sl_wisun_ota_dfu_get_fw_update_status_flag(SL_WISUN_OTA_DFU_STATUS_FW_SET_ERROR);

  if (started || downloaded || verified || set) {
    OTA_Firmware_upgrade_started_f = true;
    return true;
  }

  if (stopped || download_error || verify_error || set_error) {
    OTA_Firmware_upgrade_started_f = false;
  }

  return false;
#else
  return false;
#endif
}

// for parse meter data 
/* ISR callback: keep it short */
/***************************************************************************//**
 * @brief
 * GPIO interrupt callback for meter trigger.
 *
 ******************************************************************************/
static void meter_trigger_callback(uint8_t intNo)
{
  (void)intNo;

  /*
   * Avoid waking the meter transfer logic while an OTA update is active.
   * The LFN still sleeps normally and only wakes for real meter events.
   */
  if (app_is_ota_firmware_update_active()) {
    return;
  }

  meter_raw_count++;
  // Signal the waiting task from ISR
  if (meter_trigger_sem != NULL && !meter_transfer_window_active) {
    osSemaphoreRelease(meter_trigger_sem);
  }
}


/***************************************************************************//**
 * @brief
 * Initialize meter trigger GPIO. high to low falling edge 
 *
 *
 ******************************************************************************/
void meter_trigger_init(void)
{
    // Create the semaphore BEFORE enabling the interrupt
  if (meter_trigger_sem == NULL) {
    meter_trigger_sem = osSemaphoreNew(16, 0, NULL);
    if (meter_trigger_sem == NULL) {
      printf("[METER] semaphore create FAILED\r\n");
      return;
    }
  }
  /*
   * Enable GPIO clock.
   */
  CMU_ClockEnable(cmuClock_GPIO, true);

  /*
   * Configure meter trigger pin as input.
   *
   * If meter  drives both HIGH and LOW:
   *     gpioModeInput
   *
   * If meter output is open-drain/open-collector:
   *     use gpioModeInputPull
   *     and appropriate pull-up.
   */
  GPIO_PinModeSet(METER_TRIGGER_PORT,
                  METER_TRIGGER_PIN,
                  //gpioModeInput,
                  gpioModeInputPull,// for test with pin 
                  1); // 1 pins pullup enble 0 pins disable 

  /*
   * Initialize GPIO interrupt dispatcher.
   */
  GPIOINT_Init();

  /*
   * Register callback.
   *
   * We use interrupt number equal to pin number.
   */
  GPIOINT_CallbackRegister(METER_TRIGGER_PIN,
                           meter_trigger_callback);

  /*
   * Configure:it for falling edge and enable interrupt.
   *
   * rising edge  = disabled
   * falling edge = enabled
   * interrupt    = enabled
   */
  GPIO_ExtIntConfig(METER_TRIGGER_PORT,
                    METER_TRIGGER_PIN,
                    METER_TRIGGER_PIN,
                    false,
                    true,
                    true);

                    printf("[GPIO] PB00 trigger initialized\r\n");// for debug 
}


uint32_t meter_get_raw_count(void)
{
  uint32_t c;
  CORE_DECLARE_IRQ_STATE;
  CORE_ENTER_ATOMIC();
  c = meter_raw_count;
  CORE_EXIT_ATOMIC();
  return c;
}

uint32_t meter_get_valid_count(void)
{
  uint32_t c;
  CORE_DECLARE_IRQ_STATE;
  CORE_ENTER_ATOMIC();
  c = meter_valid_count;
  CORE_EXIT_ATOMIC();
  return c;
}


#define MAX_QLWRDRSP_HEX_LEN    1024//2048


extern sl_status_t _coap_post_test(const char *uri, const char *uart_payload, uint16_t msg_id); 

typedef struct {
    uint32_t msg_id;
    uint32_t obj_id;
    uint32_t inst_id;
    uint32_t res_id;
    bool     active;
} qlwrdrsp_session_t;
// -----------------------------------------------------------------------------
typedef struct {
  const char *command;
  const char *response;
    uint16_t    delay_ms;   /* 0 = no delay, >0 = osDelay before response */
} app_uart_command_t;


static void process_at_command(char *command);
void send_uart_response(const char *response);
sl_wisun_join_state_t sl_wisun_app_core_get_join_state(void);



static qlwrdrsp_session_t _rdrsp_session = { 0 };
static uint32_t _last_completed_msg_id = 0U;


// firmware boot related component
#include "btl_interface.h"
#include "btl_interface_storage.h"
#include "sl_iostream.h"
extern bool to_rtt;

#include <stdint.h>

#define UART_IDLE_TIMEOUT_MS      50U    // UART Timeout
#define UART_RX_THREAD_FLAG       (1UL << 0)
#define UART_IDLE_THREAD_FLAG     (1UL << 1)
char input_buff[800];//uart rx buffer size 
uint16_t len = 0;

osThreadId_t app_thr_id;
static uint32_t s_image_size = 0U;
static uint32_t s_bytes_written = 0U;


void fw_update_xmodem_init(void);
void fw_update_xmodem_start(void);
void fw_update_xmodem_process_byte(uint8_t byte);
bool fw_update_xmodem_active(void);

static osTimerId_t uart_idle_timer;
static osThreadId_t uart_task_id;



#define FW_SLOT_ID                0U

#define XMODEM_SOH                0x01U
#define XMODEM_EOT                0x04U
#define XMODEM_ACK                0x06U
#define XMODEM_NAK                0x15U
#define XMODEM_CAN                0x18U
#define XMODEM_CRC_REQUEST        'C'

#define XMODEM_PACKET_SIZE        128U

typedef enum {
  XM_STATE_IDLE = 0,
  XM_STATE_WAIT_START,
  XM_STATE_BLOCK_NUM,
  XM_STATE_BLOCK_NUM_INV,
  XM_STATE_DATA,
  XM_STATE_CRC_HI,
  XM_STATE_CRC_LO,
  XM_STATE_FINISHED,
  XM_STATE_ERROR
} xm_state_t;

static xm_state_t s_state = XM_STATE_IDLE;

static uint8_t s_expected_block = 1U;
static uint8_t s_current_block = 0U;
static uint8_t s_current_block_inv = 0U;

static uint8_t s_packet[XMODEM_PACKET_SIZE];
static uint16_t s_packet_index = 0U;
static uint8_t s_crc_hi = 0U;
static uint8_t s_crc_lo = 0U;

static uint32_t s_slot_offset = 0U;
static bool s_active = false;
static volatile bool s_finalize_pending =false;
static const app_uart_command_t at_cmd_table[] = {

  
    { "AT+CGMR",  "\nRevision: BC660KGLAAR01A01_BPJ\n\nOK\r\n", 200U },
    { "AT+IPR?",  "\n+IPR: 9600\n\nOK\r\n",                     200U },
    { "ATE0",     "\nOK\r\n",                                    200U },
    { "AT",       "\nOK\r\n",                                    200U },

    /* Power / functionality */
    { "AT+QSCLK=0",                             "\nOK\r\n", 200U },
    { "AT+CPSMS=0",                             "\nOK\r\n", 200U },
    { "AT+CFUN?",                               "\n+CFUN: 1\n\nOK\r\n", 200U },
    { "AT+CFUN=1",                              "\n+CFUN: 1\n\nOK\r\n", 200U },
    { "AT+CFUN=0",                              "\n+CFUN: 0\n\nOK\r\n", 200U },
    { "AT+QLEDMODE=0",                          "\nOK\r\n", 200U },
    { "AT+QLEDMODE?",                           "\n+QLEDMODE: 0\n\nOK\r\n", 200U },
    { "AT+CPSMS=1,,,\"00101100\",\"00000110\"", "\nOK\r\n", 200U },
    { "AT+QNBIOTEVENT=1,1",                     "\nOK\r\n", 200U },

    /* Network / SIM configuration */
    { "AT+QCFG=\"relversion\"", "\n+QCFG: \"relversion\",14\n\nOK\r\n", 200U },
    { "AT+QCFG=\"NBcategory\"", "\n+QCFG: \"NBcategory\",2\n\nOK\r\n",  200U },
    { "AT+QCFG=\"dsevent\",1",  "\nOK\r\n",                             200U },
    { "AT+CTZR=0",              "\nOK\r\n",                             200U },
    { "AT+CEREG=5",             "\nOK\r\n",                             200U },
    { "AT+CEREG?",              "\n+CEREG: 5,1,\"A028\",\"0DDA1E51\",9,,,\"11100000\",\"11100000\"\n\nOK\r\n", 200U },
    { "AT+CSCON=0",             "\nOK\r\n",                             200U },
    { "AT+CSCON?",              "\n+CSCON: 0,0\n\nOK\r\n",             200U },
    { "AT+COPS?",               "\n+COPS: 0,2,\"40470\",9\n\nOK\r\n",  200U },
    { "AT+QENG=0",              "\n+QENG: 0,1645,9,305,\"0DDA1EB7\",-96,-2,-94,17,3,\"A028\",1,11,2\n\nOK\r\n", 200U },
    { "AT+QENG=2",              "\n+QENG: 3,0,117,2\n\nOK\r\n",        200U },
    { "AT+QIDNSCFG=0",          "\n+QIDNSCFG: 0,\"\",\"\",\"\",\"\"\n\nOK\r\n", 200U },
    { "AT+QBAND?",              "\n+QBAND: 8\n\nOK\r\n",               200U },
    { "AT+QBAND=3,1,3,5",       "\nOK\r\n",                            200U },

    /* SIM / device identification */
    { "AT+CGSN=1", "\n+CGSN: 868927085197312\n\nOK\r\n",       200U },
    { "AT+CPIN?",  "\n+CPIN: READY\n\nOK\r\n",                 200U },
    { "AT+CIMI",   "\n404704099211719\n\nOK\r\n",              200U },
    { "AT+QCCID",  "\n+QCCID: 89917099409992117196\n\nOK\r\n", 200U },

    /* PDP / IPv6 */
    { "AT+QCGDEFCONT?",
      "\n+QCGDEFCONT: \"IP\",\"AIRTELSTATIC\",,,,0\n\nOK\r\n",
      200U },
    { "AT+QCGDEFCONT=\"IPV6\",\"AIRTELMETERV6\"",
      "\nOK\r\n",
      200U },
    { "AT+CGPADDR?",
      "\n+CGPADDR: 0,\"2401:4900:9851:3a20:0000:0000:0000:0002\"\n\nOK\r\n",
      200U },
    { "AT+CGACT=1", "\nOK\r\n", 200U },

    /* LwM2M configuration */
    { "AT+QLWCFG=\"CR\",3,0,7,3600,0",          "\nOK\r\n", 200U },
    { "AT+QLWCFG=\"CR\",3,0,9,100",             "\nOK\r\n", 200U },
    { "AT+QLWCFG=\"CR\",3,0,11,0",              "\nOK\r\n", 200U },
    { "AT+QLWCFG=\"CR\",3,0,13,\"1772713016\"", "\nOK\r\n", 200U },
    { "AT+QLWCFG=\"CR\",3,0,14,\"UTC+05:30\"",  "\nOK\r\n", 200U },
    { "AT+QLWCFG=\"CR\",3,0,15,\"IST \"",       "\nOK\r\n", 200U },
    { "AT+QLWCFG=\"CR\",3,0,19,\"D003200\"",    "\nOK\r\n", 200U },
    { "AT+QLWCONFIG?",
      "\n+QLWCONFIG: 0,\"2403:8600:2090:14::9\",5683,\"urn:imei:868927085197312\",864000,3\n\nOK\r\n",
      200U },
    { "AT+QLWCONFIG=0,\"2403:8600:2090:14::9\",5683,\"urn:imei:868927085197312\",864000,3",
      "\nOK\r\n",
      200U },

    /* LwM2M object list */
    { "AT+QLWADDOBJ?",
      "\n+QLWADDOBJ: 10262,0\n+QLWADDOBJ: 10263,0\n\nOK\r\n",
      200U },

    /* LwM2M object deletion */
    { "AT+QLWDELOBJ=20",    "\n+QLWDELOBJ: 20\n\nOK\r\n",    200U },
    { "AT+QLWDELOBJ=10267", "\n+QLWDELOBJ: 10267\n\nOK\r\n", 200U },
    { "AT+QLWDELOBJ=10262", "\n+QLWDELOBJ: 10262\n\nOK\r\n", 200U },
    { "AT+QLWDELOBJ=10263", "\n+QLWDELOBJ: 10263\n\nOK\r\n", 200U },

    /* LwM2M object addition */
    { "AT+QLWADDOBJ=10262,0,4,0,1,2,3",                            "\n+QLWADDOBJ: 10262,0\n\nOK\r\n", 200U },
    { "AT+QLWADDOBJ=10263,0,4,0,1,2,3",                            "\n+QLWADDOBJ: 10263,0\n\nOK\r\n", 200U },
    { "AT+QLWADDOBJ=10264,0,5,0,1,2,3,4",                          "\n+QLWADDOBJ: 10264,0\n\nOK\r\n", 200U },
    { "AT+QLWADDOBJ=10266,0,4,6000,6007,6010,6029",                "\n+QLWADDOBJ: 10266,0\n\nOK\r\n", 200U },
    { "AT+QLWADDOBJ=10266,1,4,6000,6007,6010,6029",                "\n+QLWADDOBJ: 10266,1\n\nOK\r\n", 200U },
    { "AT+QLWADDOBJ=10266,2,4,6000,6007,6010,6029",                "\n+QLWADDOBJ: 10266,2\n\nOK\r\n", 200U },
    { "AT+QLWADDOBJ=10266,3,4,6000,6007,6010,6029",                "\n+QLWADDOBJ: 10266,3\n\nOK\r\n", 200U },
    { "AT+QLWADDOBJ=10267,0,4,6000,6007,6010,6029",                "\n+QLWADDOBJ: 10267,0\n\nOK\r\n", 200U },
    { "AT+QLWADDOBJ=10267,1,4,6000,6007,6010,6029",                "\n+QLWADDOBJ: 10267,1\n\nOK\r\n", 200U },

    /* LwM2M registration — OK immediately, registered URC after 3s */
    { "AT+QLWREG",
      "\n+QLWURC: \"registering\",102,0\r\n\n+QLWREG: 0\n\nOK\r\n",
      3000U },

    /* LwM2M update — OK immediately, update URC after 5s */
    // { "AT+QLWUPDATE=0,864000",
    //   "\n+QLWUPDATE: 0,864000\n\nOK\r\n",
    //   5000U },
};

#define AT_CMD_TABLE_SIZE (sizeof(at_cmd_table) / sizeof(at_cmd_table[0]))



static uint32_t milliseconds_to_ticks(uint32_t milliseconds);

/* Meter thread: sleeps until the ISR releases the semaphore */
static void meter_task(void *argument)
{
  uint32_t last_trigger_tick = 0U;
  const uint32_t debounce_ticks = milliseconds_to_ticks(METER_DEBOUNCE_MS);
  bool trigger_seen = false;

  (void)argument;

  while (1) {
    if (osSemaphoreAcquire(meter_trigger_sem, osWaitForever) == osOK) {
      if (app_is_ota_firmware_update_active()) {
        printf("[METER] OTA active; skipping trigger window\r\n");
        continue;
      }
      uint32_t trigger_tick = osKernelGetTickCount();
      if (trigger_seen
          && (uint32_t)(trigger_tick - last_trigger_tick) < debounce_ticks) {
        continue;
      }
      trigger_seen = true;
      last_trigger_tick = trigger_tick;

      (void)osThreadFlagsClear(METER_TRANSFER_COMPLETE_FLAG);
      meter_transfer_window_active = true;
      while (osSemaphoreAcquire(meter_trigger_sem, 0U) == osOK) {
      }

      meter_valid_count++;
      printf("[METER] Falling edge detected on PB0, valid = %lu, raw = %lu\r\n",
             (unsigned long)meter_valid_count,
             (unsigned long)meter_raw_count);
#ifdef SL_CATALOG_POWER_MANAGER_PRESENT
      sl_power_manager_add_em_requirement(SL_POWER_MANAGER_EM1);
#endif
      uint32_t flags = osThreadFlagsWait(METER_TRANSFER_COMPLETE_FLAG,
                                         osFlagsWaitAny,
                                         milliseconds_to_ticks(METER_TRANSFER_TIMEOUT_MS));
#ifdef SL_CATALOG_POWER_MANAGER_PRESENT
      sl_power_manager_remove_em_requirement(SL_POWER_MANAGER_EM1);
#endif
      meter_transfer_window_active = false;
      if (flags == osFlagsErrorTimeout) {
        printf("[METER] No complete payload within %u ms\r\n",
               (unsigned int)METER_TRANSFER_TIMEOUT_MS);
      } else if ((flags & METER_TRANSFER_COMPLETE_FLAG) == 0U) {
        printf("[METER] Transfer wait failed: 0x%08lx\r\n",
               (unsigned long)flags);
      }
    }
  }
}

void meter_task_start(void)
{
  if (meter_thread_id != NULL) {
    return;   // already started
  }

  const osThreadAttr_t attr = {
    .name       = "meter_task",
    .attr_bits  = osThreadDetached,
    .stack_size = 2048,              // bytes, increase if printf overflows
    .priority   = osPriorityNormal
  };

  meter_thread_id = osThreadNew(meter_task, NULL, &attr);
  if (meter_thread_id == NULL) {
    printf("[METER] thread create FAILED\r\n");
  }
}
  

static uint32_t milliseconds_to_ticks(uint32_t milliseconds)
{
  uint32_t frequency = osKernelGetTickFreq();

  uint32_t ticks =
    (uint32_t)(((uint64_t)milliseconds * frequency + 999U) / 1000U);

  return (ticks == 0U) ? 1U : ticks;
}
void UART_SendByte(uint8_t data)
{
    uint8_t txByte = data;
    sl_iostream_write(sl_iostream_vcom_handle, &txByte, 1);
}


static void xm_send_byte(uint8_t b)
{
  sl_iostream_putchar(SL_IOSTREAM_STDOUT, b);
}

static void xm_send_string(const char *s)
{
  sl_iostream_printf(SL_IOSTREAM_STDOUT, "%s", s);
}

static uint16_t xmodem_crc16(const uint8_t *data, uint32_t len)
{
  uint16_t crc = 0U;

  for (uint32_t i = 0U; i < len; i++) {
    crc ^= ((uint16_t)data[i] << 8);

    for (uint8_t bit = 0U; bit < 8U; bit++) {
      if ((crc & 0x8000U) != 0U) {
        crc = (uint16_t)((crc << 1) ^ 0x1021U);
      } else {
        crc <<= 1;
      }
    }
  }

  return crc;
}

static bool fw_slot_begin(void)
{
  int32_t ret;
  BootloaderStorageSlot_t slotInfo;

  ret = bootloader_init();
  if (ret != BOOTLOADER_OK) {
  return false;
}

  ret = bootloader_getStorageSlotInfo(FW_SLOT_ID, &slotInfo);
  if (ret != BOOTLOADER_OK) {
  return false;
}

  if (slotInfo.length == 0U) {
    xm_send_string("ERR noslot\r\n");
    return false;
  }
 sl_iostream_printf(SL_IOSTREAM_STDOUT,
                     "slot addr=0x%08lx len=%lu\r\n",
                     (unsigned long)slotInfo.address,
                     (unsigned long)slotInfo.length);

  ret = bootloader_eraseStorageSlot(FW_SLOT_ID);
  if (ret != BOOTLOADER_OK) {
    xm_send_string("ERR erase\r\n");
    return false;
  }

  s_slot_offset = 0U;
  return true;
}

static bool fw_slot_write_packet(uint8_t *data, uint32_t len)
{
  int32_t ret;

  ret = bootloader_writeStorage(FW_SLOT_ID,
                                s_slot_offset,
                                data,
                                len);
  if (ret != BOOTLOADER_OK) {
    xm_send_string("ERR write\r\n");
    return false;
  }

  s_slot_offset += len;
  return true;
}

static bool fw_slot_finalize(void)
{
  int32_t ret;
  uint32_t bootloadList;
  BootloaderStorageSlot_t slotInfo;
  ret = bootloader_init();
  if (ret != BOOTLOADER_OK) {
  return false;
}

  ret = bootloader_getStorageSlotInfo(FW_SLOT_ID, &slotInfo);
  if (ret != BOOTLOADER_OK) {
  return false;
}

/*g_bl_verify_ret = bootloader_verifyImage(FW_SLOT_ID, NULL);
if (g_bl_verify_ret != BOOTLOADER_OK) {
  return false;
}*/

  bootloadList = FW_SLOT_ID;
  ret = bootloader_setImageToBootload(bootloadList);
  if (ret != BOOTLOADER_OK) {
    xm_send_string("ERR setboot\r\n");
    return false;
  }

  xm_send_string("VERIFY OK\r\n");
  xm_send_string("REBOOTING\r\n");

  bootloader_rebootAndInstall();
  return true;
}

void fw_update_xmodem_init(void)
{
  s_state = XM_STATE_IDLE;
  s_expected_block = 1U;
  s_current_block = 0U;
  s_current_block_inv = 0U;
  s_packet_index = 0U;
  s_crc_hi = 0U;
  s_crc_lo = 0U;
  s_slot_offset = 0U;
  s_active = false;
}

void fw_update_xmodem_start(void)
{
  if (!fw_slot_begin()) {
    s_state = XM_STATE_ERROR;
    s_active = false;
    return;
  }

  s_expected_block = 1U;
  s_packet_index = 0U;
  s_active = true;
  s_state = XM_STATE_WAIT_START;

  xm_send_string("XMODEM READY\r\n");
  xm_send_byte((uint8_t)XMODEM_CRC_REQUEST);
}

static void xm_fail_and_request_retry(void)
{
  s_packet_index = 0U;
  s_state = XM_STATE_WAIT_START;
  xm_send_byte(XMODEM_NAK);
}

void fw_update_xmodem_process_byte(uint8_t byte)
{
  uint16_t crc_calc;
  uint16_t crc_recv;

  if (!s_active) {
    return;
  }

  switch (s_state) {
    case XM_STATE_WAIT_START:
      if (byte == XMODEM_SOH) {
        s_packet_index = 0U;
        s_state = XM_STATE_BLOCK_NUM;
      } else if (byte == XMODEM_EOT) {
        xm_send_byte(XMODEM_ACK);
        s_state = XM_STATE_FINISHED;
        s_active = false;
       // (void)fw_slot_finalize();
         s_finalize_pending = true;

      } else if (byte == XMODEM_CAN) {
        xm_send_string("ABORT\r\n");
        s_state = XM_STATE_ERROR;
        s_active = false;
      } else {
        /* ignore */
      }
      break;

    case XM_STATE_BLOCK_NUM:
      s_current_block = byte;
      s_state = XM_STATE_BLOCK_NUM_INV;
      break;

    case XM_STATE_BLOCK_NUM_INV:
      s_current_block_inv = byte;

      if ((uint8_t)(s_current_block + s_current_block_inv) != 0xFFU) {
  xm_fail_and_request_retry();
  break;
}

if (s_current_block == s_expected_block) {
  s_packet_index = 0U;
  s_state = XM_STATE_DATA;
  break;
}

if (s_current_block == (uint8_t)(s_expected_block - 1U)) {
  xm_send_byte(XMODEM_ACK);      /* already got this block */
  s_packet_index = 0U;
  s_state = XM_STATE_WAIT_START; /* wait for next SOH/EOT */
  break;
}

xm_fail_and_request_retry();
break;

      s_packet_index = 0U;
      s_state = XM_STATE_DATA;
      break;

    case XM_STATE_DATA:
      s_packet[s_packet_index++] = byte;
      if (s_packet_index >= XMODEM_PACKET_SIZE) {
        s_state = XM_STATE_CRC_HI;
      }
      break;

    case XM_STATE_CRC_HI:
      s_crc_hi = byte;
      s_state = XM_STATE_CRC_LO;
      break;

    case XM_STATE_CRC_LO:
      s_crc_lo = byte;

      crc_calc = xmodem_crc16(s_packet, XMODEM_PACKET_SIZE);
      crc_recv = (uint16_t)(((uint16_t)s_crc_hi << 8) | s_crc_lo);

      if (crc_calc != crc_recv) {
        xm_fail_and_request_retry();
        break;
      }
  uint32_t remaining;
  uint32_t chunk;

  if (s_image_size < s_bytes_written) {
    s_state = XM_STATE_ERROR;
    s_active = false;
    break;
  }

  remaining = s_image_size - s_bytes_written;
  chunk = (remaining >= XMODEM_PACKET_SIZE) ? XMODEM_PACKET_SIZE : remaining;

  if (chunk == 0U) {
    s_expected_block++;
    s_packet_index = 0U;
    s_state = XM_STATE_WAIT_START;
    xm_send_byte(XMODEM_ACK);
    break;
  }

  if (!fw_slot_write_packet(s_packet, chunk)) {
    s_state = XM_STATE_ERROR;
    s_active = false;
    break;
  }

  s_bytes_written += chunk;

s_expected_block++;
s_packet_index = 0U;
s_state = XM_STATE_WAIT_START;
xm_send_byte(XMODEM_ACK);
      break;

    case XM_STATE_FINISHED:
    case XM_STATE_ERROR:
    case XM_STATE_IDLE:
    default:
      break;
  }
}
bool fw_update_xmodem_waiting_for_start = false;
bool fw_update_xmodem_active(void)
{
  return s_active;
}
// -----------------------------------------------
// UART_Send_Hex — Send uint32_t as ASCII hex string
// e.g. 0x20007FFF → sends "20007FFF\r\n"
// -----------------------------------------------

/*
 * This runs from the CMSIS-RTOS timer service context.
 * Keep it short: do not parse data or call printf() here.
 */
static void uart_idle_timer_callback(void *argument)
{
  (void)argument;

  if (uart_task_id != NULL) {
    // printf("Timer C");
    (void)osThreadFlagsSet(uart_task_id, UART_IDLE_THREAD_FLAG);
  }
}


static void process_uart_packet()
{
  if (app_is_ota_firmware_update_active()) {
    printf("[OTA] OTA firmware update in progress; dropping UART packet.\r\n");
    len = 0U;
    input_buff[0] = '\0';
    return;
  }
  /*printf("UART packet received: %u bytes\r\n ",
         (unsigned int)len );
 sl_iostream_write(sl_iostream_vcom_handle, input_buff, len);*/
 if ((input_buff[0] == 'F') && 
    (input_buff[1] == 'W') && 
    (input_buff[2] == 'X') && 
    (input_buff[3] == 'M') && 
    (input_buff[4] == 'O') && 
    (input_buff[5] == 'D') && 
    (input_buff[6] == 'E') && 
    (input_buff[7] == 'M') && 
    (input_buff[8] == ' ')) 
{
    // The size string starts exactly at index 9
    char *size_str_ptr = (char *)&input_buff[9];
    char *end_ptr;
    osStatus_t status = osThreadSuspend(app_thr_id);
    if (status == osOK) {
    printf("Wisun Task Paused...\r\n");
    }
   
    osDelay(100); 
    // Validate that there is actually data following the space
    if (*size_str_ptr == '\0' || *size_str_ptr == '\r' || *size_str_ptr == '\n') {
        xm_send_string("ERR usage: FWXMODEM <size>\r\n");
        return;
    }

    // Convert the size portion to an unsigned long safely
    unsigned long image_size_ul = strtoul(size_str_ptr, &end_ptr, 10);

    // If no conversion could be performed or size is 0
    if (size_str_ptr == end_ptr || image_size_ul == 0UL) {
        xm_send_string("ERR bad size\r\n");
        return;
    }

    // Assign variables and start the transfer
    s_image_size = (uint32_t)image_size_ul;
    s_bytes_written = 0U;
    
    printf("Entering XMODEM DFU Mode...\r\n");
     //   printf("2nd file done...\r\n");

    //fw_update_xmodem_start();
}
       if ((input_buff[0] == 'B') && input_buff[1] == 'T' && input_buff[2] == 'I'&& input_buff[3] == '-' )
        {// after getting this command BLE will enter in dfu mode and wait for new firmware on Traterm in .gbl file format
          printf("Entering:\r\n");
          fw_update_xmodem_waiting_for_start =true;
            fw_update_xmodem_start();
          //enter_dfu();
        }
      if ((len >= 2U) && (input_buff[0] == 'A') && (input_buff[1] == 'T'))
     {
    /* Null terminate */
        input_buff[len] = '\0';

        /* Remove CR/LF from the end */
        while (len > 0U && (input_buff[len - 1U] == '\r' || input_buff[len - 1U] == '\n'))
        {
            input_buff[len - 1U] = '\0';
            len--;
        }  
    process_at_command((char *)input_buff);
    }
  
}

static uint32_t last_c_tick;
static const uint32_t c_interval_ticks = 30000U;
static void uart_rx_notification_cb(void *data)
{
  (void)data;

  if (uart_task_id != NULL) {
    (void)osThreadFlagsSet(uart_task_id, UART_RX_THREAD_FLAG);
  }
}
void app_uart_input_task(void *argument)
{
  uint32_t last_byte_tick = 0U;
  const uint32_t timeout_ticks =
    milliseconds_to_ticks(UART_IDLE_TIMEOUT_MS);

  (void)argument;

  uart_task_id = osThreadGetId();

  uart_idle_timer = osTimerNew(uart_idle_timer_callback,
                               osTimerOnce,
                               NULL,
                               NULL);

  if (uart_idle_timer == NULL) {
    printf("Failed to create UART idle timer\r\n");
    return;
  }

  sl_status_t rx_cb_status =//Subscribes a callback that fires when new UART data arrives
    sli_iostream_uart_subscribe_to_new_data(sl_iostream_uart_vcom_handle,
                                           uart_rx_notification_cb,
                                           NULL);
  if (rx_cb_status != SL_STATUS_OK) {
    printf("UART RX notification subscribe failed: %ld\r\n", (long)rx_cb_status);
  }
  /*
   * Keep the UART non-blocking so the task can sleep when idle.
   * We only wake on a real RX notification or packet timeout.
   */
  sl_iostream_uart_set_read_block(sl_iostream_uart_vcom_handle, false);//Non-blocking reads — task sleeps when no data
  sl_iostream_uart_set_rx_energy_mode_restriction(sl_iostream_uart_vcom_handle, false);//Non-blocking reads — task sleeps when no data

  printf("UART RX task started; idle timeout=%lu ms\r\n",
         (unsigned long)UART_IDLE_TIMEOUT_MS);

  for (;;) {
    char received;
    bool bytes_pending = false;

    to_rtt = !fw_update_xmodem_active();
   if (fw_update_xmodem_active() && fw_update_xmodem_waiting_for_start) {
    if ((sl_sleeptimer_get_tick_count() - last_c_tick) > c_interval_ticks) {
        last_c_tick = sl_sleeptimer_get_tick_count();
        sl_iostream_putchar(SL_IOSTREAM_STDOUT, 'C');
    }
}

    for (;;) {
      sl_status_t status = sl_iostream_getchar(sl_iostream_vcom_handle, &received);
      if (status != SL_STATUS_OK) {
        break;
      }

      bytes_pending = true;

      if (fw_update_xmodem_active() && received == 0x01) {
        fw_update_xmodem_waiting_for_start = false;
      }

      if (fw_update_xmodem_active()) {
        fw_update_xmodem_process_byte(received);
      } else {
        if (len < sizeof(input_buff)) {
          input_buff[len++] = (uint8_t)received;
        } else {
          process_uart_packet();
          len = 0U;
          input_buff[len++] = (uint8_t)received;
        }

        last_byte_tick = osKernelGetTickCount();
        (void)osTimerStart(uart_idle_timer, timeout_ticks);
      }
    }

    if (!bytes_pending) {
      uint32_t flags = osThreadFlagsWait(UART_RX_THREAD_FLAG | UART_IDLE_THREAD_FLAG,
                                         osFlagsWaitAny,
                                         20U);

      if ((flags & UART_RX_THREAD_FLAG) != 0U) {
        continue;
      }

      if ((flags & UART_IDLE_THREAD_FLAG) != 0U) {
        uint32_t now = osKernelGetTickCount();

        if ((len > 0U)
            && ((uint32_t)(now - last_byte_tick) >= timeout_ticks)) {
          process_uart_packet();
          len = 0U;
        }
      }
    }
  }
}
void app_verify_task(void *argument)
{
  (void)argument;

  for (;;) {
   if (s_finalize_pending) {
  s_finalize_pending = false;
  (void)fw_slot_finalize();
}
    osDelay(10);
  }
}

// fota related work finishhere


void app_init(void)
{



  sl_hal_sysrtc_config_t sysrtc_config = SYSRTC_CONFIG_DEFAULT;
  uint32_t status;

#ifdef BTL_INTERFACE_H
  bootloader_deinit();
#endif /* BTL_INTERFACE_H */

#ifdef    SL_MX25_FLASH_SHUTDOWN_H
  sl_mx25_flash_shutdown(); // Needs refining to allow bootloader_getStorageInfo(), etc. in OTA code
#endif /* SL_MX25_FLASH_SHUTDOWN_H */

  status = sl_hal_sysrtc_get_status();
  if (!(status & SYSRTC_STATUS_RUNNING)) {
    /**
     * SYSRTC is needed for RAIL timer synchronization. If it's not started
     * by sleep timer, it must be started manually. Peripheral bus clock is
     * enabled by device init/clock manager.
     */
    sl_hal_sysrtc_init(&sysrtc_config);
    sl_hal_sysrtc_enable();
  }

#ifdef    SL_WISUN_CRASH_HANDLER_H
  sl_wisun_crash_handler_init();
#endif /* SL_WISUN_CRASH_HANDLER_H */

#ifdef    SL_CATALOG_WISUN_COAP_PRESENT
  #ifdef APP_COAP_H
    #if SL_WISUN_COAP_RESOURCE_HND_MAX_RESOURCES < 20
      #pragma message("SL_WISUN_COAP_RESOURCE_HND_MAX_RESOURCES needs to be increased to avoid an assert during app_coap_resources_init(); Count the number of calls to sl_wisun_coap_rhnd_resource_add)( in app_coap.c to get an idea of the required value)")
    #endif
    app_coap_resources_init();
  #endif /* APP_COAP_H */
#endif /* SL_CATALOG_WISUN_COAP_PRESENT */

#ifdef    APP_ACTION_SCHEDULER_H
  app_scheduler_action_init();
#endif /* APP_ACTION_SCHEDULER_H */

  /* Creating App main thread */
  const osThreadAttr_t app_task_attr = {
    .name        = "app_task",
    .attr_bits   = osThreadDetached,
    .cb_mem      = NULL,
    .cb_size     = 0,
    .stack_mem   = NULL,
    .stack_size  = APP_STACK_SIZE_BYTES,
    .priority    = osPriorityNormal,
    .tz_module   = 0
  };

  printf("%s/%s starting '%s' thread with stack_size of %4ld words\n",
        __FILE__, __FUNCTION__,
        app_task_attr.name,
        app_task_attr.stack_size);

   app_thr_id = osThreadNew(app_task,
                                        NULL,
                                        &app_task_attr);
  assert(app_thr_id != NULL);
//uart added
// uncomment below line if if trigger pin added)
// 1. Create the meter trigger semaphore FIRST
  // meter_trigger_sem = osSemaphoreNew(1, 0, NULL); // max=1, initial=0 (blocked)
  // assert(meter_trigger_sem != NULL);

  static const osThreadAttr_t uart_task_attr = {
    .name        = "uart_rx",
    .attr_bits   = osThreadDetached,
    .cb_mem      = NULL,
    .cb_size     = 0U,
    .stack_mem   = NULL,
    .stack_size  = 4096U,
    .priority    = osPriorityNormal1,
    .tz_module   = 0U
  };

  uart_task_id = osThreadNew(app_uart_input_task,
                                          NULL,
                                          &uart_task_attr);
  assert(uart_task_id != NULL);

  printf("'%s' thread started\n", uart_task_attr.name);



  //verify task
  static const osThreadAttr_t verify_task_attr = {
    .name        = "verify",
    .attr_bits   = osThreadDetached,
    .cb_mem      = NULL,
    .cb_size     = 0U,
    .stack_mem   = NULL,
    .stack_size  = 1024U,
    .priority    = osPriorityBelowNormal,
    .tz_module   = 0U
  };

  osThreadId_t verify_task_id = osThreadNew(app_verify_task,
                                            NULL,
                                          &verify_task_attr);
  assert(verify_task_id != NULL);

  printf("'%s' thread started\n", verify_task_attr.name);
}


 void send_uart_response(const char *response)
{
  if (response != NULL) {
    sl_iostream_write(sl_iostream_vcom_handle, response, strlen(response));
  }
}
 
static sl_status_t _send_qlwrdrsp_block_as_coap_post(const qlwrdrsp_session_t *session,
                                                       const char              *hex_data,
                                                       uint32_t                 status,
                                                       uint32_t                 seq,
                                                       uint32_t                 type,
                                                       uint32_t                 len,
                                                       uint32_t                 remaining);
                                               
static void handle_qlwcfg(const char *args);
static void handle_qlwrdrspex(const char *args);

static const char *app_wisun_state_to_string(sl_wisun_join_state_t state)
{
  switch (state) {
    case SL_WISUN_JOIN_STATE_DISCONNECTED:
      return "DISCONNECTED";
    case SL_WISUN_JOIN_STATE_SELECT_PAN:
      return "SELECT_PAN";
    case SL_WISUN_JOIN_STATE_AUTHENTICATE:
      return "AUTHENTICATE";
    case SL_WISUN_JOIN_STATE_ACQUIRE_PAN_CONFIG:
      return "ACQUIRE_PAN_CONFIG";
    case SL_WISUN_JOIN_STATE_CONFIGURE_ROUTING:
      return "CONFIGURE_ROUTING";
    case SL_WISUN_JOIN_STATE_OPERATIONAL:
      return "OPERATIONAL";
    case SL_WISUN_JOIN_STATE_DISCONNECTING:
      return "DISCONNECTING";
    case SL_WISUN_JOIN_STATE_PARENT_SELECT:
      return "PARENT_SELECT";
    case SL_WISUN_JOIN_STATE_DHCP:
      return "DHCP";
    case SL_WISUN_JOIN_STATE_EARO:
      return "EARO";
    case SL_WISUN_JOIN_STATE_DAO:
      return "DAO";
    default:
      return "UNKNOWN";
  }
}

static const char *app_wisun_device_type_to_string(sl_wisun_device_type_t type)
{
  switch (type) {
    // case SL_WISUN_FFN:
    //   return "FFN";
    case SL_WISUN_LFN:
      return "LFN";
    case SL_WISUN_ROUTER:
      return "ROUTER";
    default:
      return "UNKNOWN";
  }
}

static const char *app_wisun_regulation_to_string(sl_wisun_regulation_t regulation)
{
  switch (regulation) {
    case SL_WISUN_REGULATION_NONE:
      return "NONE";
    case SL_WISUN_REGULATION_ARIB:
      return "ARIB";
    case SL_WISUN_REGULATION_WPC:
      return "WPC";
    case SL_WISUN_REGULATION_ETSI:
      return "ETSI";
    default:
      return "UNKNOWN";
  }
}

static void app_format_mac_string(const sl_wisun_mac_address_t *mac, char *string, size_t string_size)
{
  if (mac == NULL || string == NULL || string_size == 0U) {
    return;
  }

  snprintf(string, string_size,
           "%02x%02x%02x%02x%02x%02x%02x%02x",
           (unsigned int)mac->address[0],
           (unsigned int)mac->address[1],
           (unsigned int)mac->address[2],
           (unsigned int)mac->address[3],
           (unsigned int)mac->address[4],
           (unsigned int)mac->address[5],
           (unsigned int)mac->address[6],
           (unsigned int)mac->address[7]);
}


static void app_get_primary_parent_info(sl_wisun_neighbor_info_t *parent_info,
                                        sl_wisun_mac_address_t *parent_mac,
                                        int8_t *rssi_dbm,
                                        int8_t *rsl_in_dbm,
                                        int8_t *rsl_out_dbm)
{
  sl_status_t ret;
  uint8_t neighbor_count = 0U;
  uint8_t i;
  sl_wisun_mac_address_t *neighbor_mac_addresses = NULL;
  sl_wisun_neighbor_info_t info = { 0 };

  // ── Initialize outputs ────────────────────────────────────────────────
  if (parent_info  != NULL) { memset(parent_info, 0, sizeof(*parent_info)); }
  if (parent_mac   != NULL) { memset(parent_mac,  0, sizeof(*parent_mac));  }
  if (rssi_dbm     != NULL) { *rssi_dbm    = 0; }
  if (rsl_in_dbm   != NULL) { *rsl_in_dbm  = 0; }
  if (rsl_out_dbm  != NULL) { *rsl_out_dbm = 0; }

  // ── LFN: get neighbor count ───────────────────────────────────────────
  // For LFN, neighbor_count is always small (1 primary parent + optional secondary)
  ret = sl_wisun_get_neighbor_count(&neighbor_count);
  if (ret != SL_STATUS_OK || neighbor_count == 0U) {
    return;
  }

  neighbor_mac_addresses = sl_malloc(sizeof(sl_wisun_mac_address_t) * neighbor_count);
  if (neighbor_mac_addresses == NULL) {
    return;
  }

  ret = sl_wisun_get_neighbors(&neighbor_count, neighbor_mac_addresses);
  if (ret != SL_STATUS_OK) {
    sl_free(neighbor_mac_addresses);
    return;
  }

  // ── LFN: scan for primary parent only ────────────────────────────────
  // LFN has only 1 primary parent — break immediately when found
  for (i = 0U; i < neighbor_count; i++) {
    memset(&info, 0, sizeof(info));

    ret = sl_wisun_get_neighbor_info(&neighbor_mac_addresses[i], &info);
    if (ret != SL_STATUS_OK) {
      continue;
    }

    if (info.type != SL_WISUN_NEIGHBOR_TYPE_PRIMARY_PARENT) {
      continue;  // Skip non-primary neighbors immediately
    }

    // ── Found primary parent — fill outputs ──────────────────────────
    if (parent_info != NULL) { *parent_info = info; }
    if (parent_mac  != NULL) { *parent_mac  = neighbor_mac_addresses[i]; }

    // RSL conversion: raw value - 174 = dBm
    // ref: info.rsl_in / rsl_out are raw RSL units
    if (rssi_dbm    != NULL) { *rssi_dbm    = info.rssi; }
    if (rsl_in_dbm  != NULL) { *rsl_in_dbm  = (int8_t)((int16_t)info.rsl_in  - 174); }
    if (rsl_out_dbm != NULL) { *rsl_out_dbm = (int8_t)((int16_t)info.rsl_out - 174); }

    break;  // LFN has only one primary parent — no need to continue
  }

  sl_free(neighbor_mac_addresses);
}
  static void app_send_lfn_info(void)
{
  char line[128];  // Small line buffer instead of one giant buffer

  sl_wisun_join_state_t join_state = SL_WISUN_JOIN_STATE_DISCONNECTED;
  sl_wisun_network_info_t network_info = { 0 };
  sl_wisun_statistics_t stats          = { 0 };
  sl_wisun_statistics_t phy_stats      = { 0 };
  sl_wisun_mac_address_t node_mac      = { 0 };
  sl_wisun_mac_address_t br_mac        = { 0 };
  sl_wisun_neighbor_info_t parent_info = { 0 };
  in6_addr_t global_addr               = { 0 };
  in6_addr_t link_local_addr           = { 0 };
  char node_mac_str[32];
  char br_mac_str[32];
  char global_addr_str[48];
  char link_local_addr_str[48];
  char stack_version[32]   = "unknown";
  char reg_domain_str[16]  = "unknown";
  int8_t br_rssi_dbm       = 0;
  int8_t br_rsl_in_dbm     = 0;
  int8_t br_rsl_out_dbm    = 0;
  uint8_t major = 0U, minor = 0U, patch = 0U;
  uint16_t build = 0U;
  sl_status_t ret;
  const app_settings_wisun_t *cfg = NULL;
  uint8_t network_index = 0U;

  // Active PHY variables
  uint8_t active_reg_domain  = 0U;
  uint8_t active_chan_plan_id = 0U;
  uint8_t active_phy_mode_id  = 0U;
  sl_wisun_phy_config_type_t active_phy_type = SL_WISUN_PHY_CONFIG_FAN11;

  // ── Gather config ──────────────────────────────────────────────────────
  app_parameter_mutex_acquire();
  if (app_parameters.network_count > 0U) {
    network_index = app_parameters.network_index % app_parameters.network_count;
  }
  if (network_index >= MAX_NETWORK_CONFIGS) {
    network_index = 0U;
  }
  cfg = &network[network_index];
  app_parameter_mutex_release();

  // Fallback PHY values from cfg
  active_reg_domain   = cfg->phy.config.fan11.reg_domain;
  active_chan_plan_id  = cfg->phy.config.fan11.chan_plan_id;
  active_phy_mode_id  = cfg->phy.config.fan11.phy_mode_id;
  active_phy_type     = cfg->phy.type;

  // ── Stack API calls ────────────────────────────────────────────────────
  ret = sl_wisun_get_join_state(&join_state);
  if (ret != SL_STATUS_OK) {
    join_state = SL_WISUN_JOIN_STATE_DISCONNECTED;
  }

  ret = sl_wisun_get_network_info(&network_info);
  if (ret != SL_STATUS_OK) {
    memset(&network_info, 0, sizeof(network_info));
  }

  ret = sl_wisun_get_mac_address(&node_mac);
  if (ret != SL_STATUS_OK) {
    memset(&node_mac, 0, sizeof(node_mac));
  }

  ret = sl_wisun_get_ip_address(SL_WISUN_IP_ADDRESS_TYPE_GLOBAL, &global_addr);
  if (ret != SL_STATUS_OK) {
    snprintf(global_addr_str, sizeof(global_addr_str), "N/A");
  } else {
    inet_ntop(AF_INET6, &global_addr, global_addr_str, sizeof(global_addr_str));
  }

  ret = sl_wisun_get_ip_address(SL_WISUN_IP_ADDRESS_TYPE_LINK_LOCAL, &link_local_addr);
  if (ret != SL_STATUS_OK) {
    snprintf(link_local_addr_str, sizeof(link_local_addr_str), "N/A");
  } else {
    inet_ntop(AF_INET6, &link_local_addr, link_local_addr_str, sizeof(link_local_addr_str));
  }

  app_get_primary_parent_info(&parent_info, &br_mac,
                               &br_rssi_dbm, &br_rsl_in_dbm, &br_rsl_out_dbm);

  ret = sl_wisun_get_stack_version(&major, &minor, &patch, &build);
  if (ret == SL_STATUS_OK) {
    snprintf(stack_version, sizeof(stack_version),
             "%u.%u.%u_b%u", major, minor, patch, build);
  }

  app_format_mac_string(&node_mac, node_mac_str, sizeof(node_mac_str));
  app_format_mac_string(&br_mac,   br_mac_str,   sizeof(br_mac_str));

  (void)sl_wisun_get_statistics(SL_WISUN_STATISTICS_TYPE_REGULATION, &stats);
  (void)sl_wisun_get_statistics(SL_WISUN_STATISTICS_TYPE_PHY, &phy_stats);

  // ── Active PHY from phy_list ───────────────────────────────────────────
  app_wisun_phy_list_t *phy_list = app_wisun_get_phy_list(NULL);
  if (phy_list != NULL) {
    active_phy_type = phy_list->phy_cfg.type;
    switch (active_phy_type) {
      case SL_WISUN_PHY_CONFIG_FAN11:
        active_reg_domain   = phy_list->phy_cfg.config.fan11.reg_domain;
        active_chan_plan_id  = phy_list->phy_cfg.config.fan11.chan_plan_id;
        active_phy_mode_id  = phy_list->phy_cfg.config.fan11.phy_mode_id;
        break;
      case SL_WISUN_PHY_CONFIG_FAN10:
        active_reg_domain   = phy_list->phy_cfg.config.fan10.reg_domain;
        active_chan_plan_id  = 0U;
        active_phy_mode_id  = 0U;
        break;
      default:
        break;
    }
    app_wisun_destroy_phy_list(phy_list);
  }

  snprintf(reg_domain_str, sizeof(reg_domain_str), "%s",
           app_wisun_trace_util_reg_domain_to_str(active_reg_domain));

  // ── Send response line by line ─────────────────────────────────────────
  send_uart_response("\n+LFNINFO:\n");

  // Network section
  send_uart_response("  -- Network --\n");
  snprintf(line, sizeof(line), "  network_index    = %u\n", (unsigned int)network_index);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  network_name     = \"%s\"\n", cfg->network_name);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  network_size     = %u\n", (unsigned int)cfg->network_size);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  pan_id           = 0x%04X (%u)\n",
           (unsigned int)network_info.pan_id, (unsigned int)network_info.pan_id);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  fan_version      = %d\n", (int)cfg->fan_version);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  join_state       = %d (%s)\n",
           (int)join_state, app_wisun_state_to_string(join_state));
  send_uart_response(line);

  // Device section
  send_uart_response("\n  -- Device --\n");
  snprintf(line, sizeof(line), "  device_type      = %d (%s)\n",
           (int)cfg->device_type, app_wisun_device_type_to_string(cfg->device_type));
  send_uart_response(line);
  snprintf(line, sizeof(line), "  node_mac         = \"%s\"\n", node_mac_str);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  stack_version    = \"%s\"\n", stack_version);
  send_uart_response(line);

  // IP section
  send_uart_response("\n  -- IP Addresses --\n");
  snprintf(line, sizeof(line), "  global_ipv6      = %s\n", global_addr_str);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  link_local_ipv6  = %s\n", link_local_addr_str);
  send_uart_response(line);

  // PHY section
  send_uart_response("\n  -- PHY --\n");
  snprintf(line, sizeof(line), "  phy_cfg_type     = %s\n",
           app_wisun_trace_util_phy_cfg_type_to_str(active_phy_type));
  send_uart_response(line);
  snprintf(line, sizeof(line), "  reg_domain       = %u (%s)\n",
           (unsigned int)active_reg_domain, reg_domain_str);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  chan_plan_id     = %u\n", (unsigned int)active_chan_plan_id);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  phy_mode_id      = %u\n", (unsigned int)active_phy_mode_id);
  send_uart_response(line);

  snprintf(line, sizeof(line), "  tx_power_ddbm    = %d\n", (int)cfg->tx_power_ddbm);
  send_uart_response(line);

  // Regulatory section
  send_uart_response("\n  -- Regulatory --\n");
  snprintf(line, sizeof(line), "  reg_domain_name  = %s\n", reg_domain_str);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  regulation       = %d (%s)\n",
           (int)cfg->regulation, app_wisun_regulation_to_string(cfg->regulation));
  send_uart_response(line);

  // Parent/BR section
  send_uart_response("\n  -- Parent/Border Router --\n");
  snprintf(line, sizeof(line), "  br_mac           = \"%s\"\n", br_mac_str);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  br_rssi_dbm      = %d\n", (int)br_rssi_dbm);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  br_rsl_in_dbm    = %d\n", (int)br_rsl_in_dbm);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  br_rsl_out_dbm   = %d\n", (int)br_rsl_out_dbm);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  parent_lifetime  = %lu sec\n", (unsigned long)parent_info.lifetime);
  send_uart_response(line);
  snprintf(line, sizeof(line), "  parent_is_lfn    = %u\n", (unsigned int)parent_info.is_lfn);
  send_uart_response(line);

  send_uart_response("\nOK\r\n");
}

static void process_at_command(char *command)
{
    if (app_is_ota_firmware_update_active()) {
        printf("[OTA] Firmware update in progress; ignoring AT command: %s\r\n", command);
        return;
    }
    /* Local replies that don't need the network */
    if (strcmp(command, "AT+QLWSTATUS?") == 0) {
        char response[40];
        snprintf(response, sizeof(response),
                 "\n+QLWSTATUS: %u\n\nOK\r\n", (unsigned int)qlw_status);
        send_uart_response(response);
        qlw_status = 2;
        return;
    }

    if (strcmp(command, "AT+DEVICEINFO?") == 0) {
       app_send_lfn_info();
      return;
    }
    if (strcmp(command, "AT+LFNRESET") == 0) {
    send_uart_response("\nOK\r\n");   // Send OK before reset
    NVIC_SystemReset();                     // NVIC reset 
    return;                            //
  }

    if (strcmp(command, "AT+QSCLK=1") == 0) {
        send_uart_response("\r\nOK\r\n");
        osDelay(pdMS_TO_TICKS(2000U));
        send_uart_response("\r\n+CEREG: 1,\"A028\",\"0DDA1E51\",9,,,\"00000110\",\"00101100\"\r\n");
        osDelay(pdMS_TO_TICKS(6000U));
        send_uart_response("\r\n+QNBIOTEVENT: \"ENTER PSM\"\r\n");
        osDelay(pdMS_TO_TICKS(2000U));
        send_uart_response("\r\n+QNBIOTEVENT: \"ENTER DEEPSLEEP\"\r\n");
        return;
    }
   

uint16_t synthetic_msg_id = lfn_coap_post_msg_id++; // dummy message id for test purpose // 
if (strcmp(command, "AT+QLWUPDATE=0,864000") == 0)
{
      send_uart_response("\n+QLWUPDATE: 0,864000\n\nOK\r\n");
      osDelay(pdMS_TO_TICKS(4000U));
      
    static char qlwurc_cmd[64];
    
    snprintf(qlwurc_cmd, sizeof(qlwurc_cmd),
             "\n+QLWURC: \"read\",%u,10262,0,2\n",  // this URC need to send from leshan server to GET 10262 object and its resource ,currently send here to just automated 10262 and resources read 
             synthetic_msg_id);

    printf("[QLWUPDATE] Sending synthetic read: %s\r\n", qlwurc_cmd);
    send_uart_response(qlwurc_cmd);
    return;
  }

bool is_qlwcfg   = (strncmp(command, "AT+QLWCFG=", 10) == 0);
bool is_fota     = (strncmp(command, "AT+QFOTACFG=", 12) == 0);

bool is_rdrspex  = (strncmp(command, "AT+QLWRDRSPEX=", 14) == 0);  // 10 fields   //msg_id,status,obj_id,inst_id,res_id,seq,type,len,"hex_data",remaining //format for send data to leshan 

if (is_qlwcfg || is_fota ||  is_rdrspex) {
    if (is_qlwcfg) {
        handle_qlwcfg(command + 10);
    } else if (is_fota) {
        send_uart_response("\nOK\r\n");
        _coap_post_test(NULL, command + 12, 0U);
    } else if (is_rdrspex) {
        handle_qlwrdrspex(command + 14);
    } 
    return;
}
    /* Table lookup for canned replies */ // these commands are for testing purpose only and will be removed in final release
    for (size_t i = 0U; i < AT_CMD_TABLE_SIZE; i++) {
        if (strcmp(command, at_cmd_table[i].command) == 0) {
            if (at_cmd_table[i].delay_ms > 0U) {
                osDelay(pdMS_TO_TICKS(at_cmd_table[i].delay_ms));
            }
            send_uart_response(at_cmd_table[i].response);
            return;
        }
    }
}

static void handle_qlwcfg(const char *payload)
{
    unsigned int obj;
    unsigned int inst;
    unsigned int res;
    char uri[SL_WISUN_COAP_URI_PATH_MAX_SIZE];

    if (sscanf(payload, "\"CR\",%u,%u,%u", &obj, &inst, &res) != 3) {
        send_uart_response("\nERROR\r\n");
        return;
    }

    snprintf(uri, sizeof(uri), "/%u/%u/%u", obj, inst, res);
    send_uart_response("\nOK\r\n");
    _coap_post_test(uri, payload, 0U);
}

static void handle_qlwrdrspex(const char *args)
{
    unsigned int msg_id    = 0U;
    unsigned int status    = 0U;
    unsigned int obj_id    = 0U;
    unsigned int inst_id   = 0U;
    unsigned int res_id    = 0U;
    unsigned int seq       = 0U;
    unsigned int type      = 0U;
    unsigned int len       = 0U;
    unsigned int remaining = 0U;

    static char hex_data[MAX_QLWRDRSP_HEX_LEN];

    int parsed = sscanf(args,
                        "%u,%u,%u,%u,%u,%u,%u,%u,\"%1023[^\"]\",%u",
                        &msg_id, &status,
                        &obj_id, &inst_id, &res_id,
                        &seq, &type, &len,
                        hex_data,
                        &remaining);

    if (parsed != 10) {
        printf("[QLWRDRSPEX] Parse failed, got %d fields\r\n", parsed);
        return;
    }

    if (msg_id == _last_completed_msg_id) {
        printf("[QLWRDRSPEX] Duplicate msg_id=%u ignored\r\n", msg_id);
        return;
    }

    send_uart_response("\r\nOK\r\n");

    if (seq == 0U || !_rdrsp_session.active || _rdrsp_session.msg_id != msg_id) {
        memset(&_rdrsp_session, 0, sizeof(_rdrsp_session));
        _rdrsp_session.msg_id    = msg_id;
        _rdrsp_session.obj_id    = obj_id;
        _rdrsp_session.inst_id   = inst_id;
        _rdrsp_session.res_id    = res_id;
        _rdrsp_session.active    = true;
        printf("[QLWRDRSPEX] New session: msg_id=%u\r\n", msg_id);
    }

    printf("[QLWRDRSPEX] seq=%u remaining=%u len=%u\r\n", seq, remaining, len);

    sl_status_t send_status =
      _send_qlwrdrsp_block_as_coap_post(&_rdrsp_session, hex_data,
                                         status, seq, type, len, remaining);

    if (remaining == 0U) {
        _last_completed_msg_id = msg_id;
        memset(&_rdrsp_session, 0, sizeof(_rdrsp_session));
        _rdrsp_session.active = false;
        printf("[QLWRDRSPEX] Session complete msg_id=%u\r\n", msg_id);
        if (send_status == SL_STATUS_OK && meter_thread_id != NULL) {
            uint32_t flag_status =
              osThreadFlagsSet(meter_thread_id, METER_TRANSFER_COMPLETE_FLAG);
            if ((flag_status & osFlagsError) != 0U) {
                printf("[METER] Failed to signal payload completion: 0x%08lx\r\n",
                       (unsigned long)flag_status);
            }
        }
    }
}

 //meter data 10262 object and its resources parse here and send sequentally here 

/* CRC-16 CCITT (XMODEM) — same algorithm as sli_cpc_get_crc_sw()
   in platform/service/cpc/src/sl_cpc_crc.c                        */
static sl_status_t _send_qlwrdrsp_block_as_coap_post(const qlwrdrsp_session_t *session,
                                                       const char              *hex_data,
                                                       uint32_t                 status,
                                                       uint32_t                 seq,
                                                       uint32_t                 type,
                                                       uint32_t                 len,
                                                       uint32_t                 remaining)
{
    char uri[SL_WISUN_COAP_URI_PATH_MAX_SIZE];

    if (session == NULL || hex_data == NULL) {
        return SL_STATUS_INVALID_PARAMETER;
    }

    static char post_payload[MAX_QLWRDRSP_HEX_LEN + 128];
    memset(post_payload, 0, sizeof(post_payload));

    /* Build URI first */
    snprintf(uri, sizeof(uri), "/%u/%u/%u",
             (unsigned int)session->obj_id,
             (unsigned int)session->inst_id,
             (unsigned int)session->res_id);

    /* Build payload without CRC first */
    int payload_len = snprintf(post_payload, sizeof(post_payload),
                               "%u,%u,%u,%u,%u,%u,%u,%u,\"%s\",%u",
                               (unsigned int)session->msg_id,
                               (unsigned int)status,
                               (unsigned int)session->obj_id,
                               (unsigned int)session->inst_id,
                               (unsigned int)session->res_id,
                               (unsigned int)seq,
                               (unsigned int)type,
                               (unsigned int)len,
                               hex_data,
                               (unsigned int)remaining);

    if (payload_len <= 0 || (size_t)payload_len >= sizeof(post_payload)) {
        printf("[CoAP POST] payload build failed\r\n");
        return SL_STATUS_FAIL;
    }



    printf("[CoAP POST] uri=%s seq=%u remaining=%u msg_id=%u payload_len=%d\r\n",
           uri, (unsigned int)seq, (unsigned int)remaining,
           (unsigned int)session->msg_id, payload_len);

    sl_status_t r = _coap_post_test(uri, post_payload, (uint16_t)session->msg_id);
    if (r != SL_STATUS_OK) {
        printf("[CoAP POST] send failed: 0x%04x\r\n", (unsigned int)r);
    }
    return r;
}
