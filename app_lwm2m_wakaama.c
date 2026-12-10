#include "app_lwm2m_wakaama.h"

#ifdef APP_LWM2M_WAKAAMA_ENABLE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app_lwm2m_wakaama_config.h"
#include "app_timestamp.h"
#include "app_udp_server.h"
#include "cmsis_os2.h"
#include "lwm2mclient.h"
#include "psa/crypto.h"
#include "socket/socket.h"
#include "er-coap-13.h"
#include "object_water_meter.h"
#include "lwm2mclient.h"
extern char device_mac_string[40];

static bool lwm2m_seed_valid;
static bool registration_request_pending;
static uint16_t registration_request_mid;
static uint8_t registration_request_token[COAP_TOKEN_LEN];
static uint8_t registration_request_token_len;

void *lwm2m_malloc(size_t size)
{
  return malloc(size);
}

void lwm2m_free(void *ptr)
{
  free(ptr);
}

char *lwm2m_strdup(const char *str)
{
  size_t length;
  char *copy;

  if (str == NULL) {
    return NULL;
  }

  length = strlen(str) + 1U;
  copy = lwm2m_malloc(length);
  if (copy != NULL) {
    memcpy(copy, str, length);
  }
  return copy;
}

int lwm2m_strncmp(const char *str1, const char *str2, size_t count)
{
  return strncmp(str1, str2, count);
}

int lwm2m_strcasecmp(const char *str1, const char *str2)
{
  unsigned char ch1;
  unsigned char ch2;

  do {
    ch1 = (unsigned char)*str1++;
    ch2 = (unsigned char)*str2++;
    if ((ch1 >= 'A') && (ch1 <= 'Z')) {
      ch1 = (unsigned char)(ch1 + ('a' - 'A'));
    }
    if ((ch2 >= 'A') && (ch2 <= 'Z')) {
      ch2 = (unsigned char)(ch2 + ('a' - 'A'));
    }
    if (ch1 != ch2) {
      return (int)ch1 - (int)ch2;
    }
  } while (ch1 != '\0');

  return 0;
}

int lwm2m_seed(void)
{
  uint32_t seed;
  psa_status_t status = psa_generate_random((uint8_t *)&seed, sizeof(seed));

  if (status != PSA_SUCCESS) {
    lwm2m_seed_valid = false;
    printf("[LwM2M] Failed to generate random seed: %ld\r\n", (long)status);
    return 0;
  }

  lwm2m_seed_valid = true;
  return (int)(seed & 0x7FFFFFFFU);
}

typedef struct {
  uint16_t length;
  uint8_t payload[APP_LWM2M_WAKAAMA_MAX_PACKET_SIZE];
} lwm2m_rx_packet_t;

typedef struct {
  uint8_t marker;
} lwm2m_session_t;

static lwm2m_context_t *lwm2m_context;
static lwm2m_object_t *security_object;
static lwm2m_object_t *server_object;
static lwm2m_object_t *device_object;
static lwm2m_object_t *water_meter_object;
static lwm2m_object_t *object_list[16];
static sockaddr_in6_t server_address;
static int32_t lwm2m_socket = SOCKET_INVALID_ID;
static osMessageQueueId_t rx_queue;
static osSemaphoreId_t rx_semaphore;
static bool raw_socket_registered;
static uint64_t retry_after_sec;
static lwm2m_session_t session;
int g_reboot;

static bool parse_server_uri(const char *uri, sockaddr_in6_t *address);
static bool ensure_transport(void);
static bool start_client(void);
static void stop_client(void);
static bool receive_callback(int32_t sockid,
                             const uint8_t *payload,
                             uint16_t payload_len,
                             const sockaddr_in6_t *src_addr,
                             const sockaddr_in6_t *dst_addr);
static void log_registration_request(uint8_t *payload, size_t payload_len);
static void log_registration_response(uint8_t *payload, uint16_t payload_len);
static bool response_matches_registration(const coap_packet_t *message);
//arman 
static void schedule_registration_update(void);

time_t lwm2m_gettime(void)
{
  return (time_t)now_sec();
}

void *lwm2m_connect_server(uint16_t sec_obj_inst_id, void *user_data)
{
  (void)sec_obj_inst_id;
  (void)user_data;
  return (lwm2m_context != NULL) ? &session : NULL;
}

void lwm2m_close_connection(void *session_handle, void *user_data)
{
  (void)session_handle;
  (void)user_data;
}

uint8_t lwm2m_buffer_send(void *session_handle,
                          uint8_t *buffer,
                          size_t length,
                          void *user_data)
{
  int32_t sent;

  (void)user_data;
  if ((session_handle != &session)
      || (buffer == NULL)
      || (length == 0U)
      || (length > APP_LWM2M_WAKAAMA_MAX_PACKET_SIZE)
      || (lwm2m_socket == SOCKET_INVALID_ID)) {
    return COAP_500_INTERNAL_SERVER_ERROR;
  }

  sent = sendto(lwm2m_socket,
                buffer,
                length,
                0,
                (const struct sockaddr *)&server_address,
                sizeof(server_address));
  if (sent != (int32_t)length) {
    printf("[LwM2M] UDP send failed: %ld of %u bytes\r\n",
           (long)sent,
           (unsigned int)length);
    return COAP_500_INTERNAL_SERVER_ERROR;
  }

  log_registration_request(buffer, length);
  return COAP_NO_ERROR;
}

bool lwm2m_session_is_equal(void *session1, void *session2, void *user_data)
{
  (void)user_data;
  return session1 == session2;
}

void lwm2m_session_remove(void *session_handle)
{
  (void)session_handle;
}

static bool parse_server_uri(const char *uri, sockaddr_in6_t *address)
{
  const char *host_start;
  const char *host_end;
  const char *port_start;
  char host[INET6_ADDRSTRLEN];
  char *end;
  unsigned long port;
  size_t host_len;

  if ((uri == NULL) || (address == NULL)
      || (strncmp(uri, "coap://[", 8U) != 0)) {
    return false;
  }

  host_start = uri + 8U;
  host_end = strchr(host_start, ']');
  if ((host_end == NULL) || (host_end[1] != ':')) {
    return false;
  }

  host_len = (size_t)(host_end - host_start);
  if ((host_len == 0U) || (host_len >= sizeof(host))) {
    return false;
  }
  memcpy(host, host_start, host_len);
  host[host_len] = '\0';

  port_start = host_end + 2;
  if (*port_start == '\0') {
    return false;
  }
  port = strtoul(port_start, &end, 10);
  if ((*end != '\0') || (port == 0UL) || (port > UINT16_MAX)) {
    return false;
  }

  memset(address, 0, sizeof(*address));
  address->sin6_family = AF_INET6;
  address->sin6_port = htons((uint16_t)port);
  return inet_pton(AF_INET6, host, &address->sin6_addr) == 1;
}

static void log_registration_request(uint8_t *payload, size_t payload_len)
{
  coap_packet_t message;
  char *path;

  if ((payload_len > UINT16_MAX)
      || (coap_parse_message(&message, payload, (uint16_t)payload_len) != NO_ERROR)) {
    return;
  }

  if ((message.code == COAP_POST) && (message.uri_path != NULL)) {
    path = coap_get_multi_option_as_path_string(message.uri_path);
    if (path != NULL) {
      if (strcmp(path, "/rd") == 0) {
        registration_request_pending = true;
        registration_request_mid = message.mid;
        registration_request_token_len = message.token_len;
        memcpy(registration_request_token,
               message.token,
               registration_request_token_len);
        printf("[LwM2M] TX registration: POST %s to %s (MID=%u, %u bytes)\r\n",
               path,
               APP_LWM2M_WAKAAMA_SERVER_URI,
               (unsigned int)registration_request_mid,
               (unsigned int)payload_len);
      } //arman
        else if (strncmp(path, "/rd/", 4U) == 0) {
        printf("[LwM2M] TX registration update: POST %s to %s (MID=%u, %u bytes)\r\n",
               path,
               APP_LWM2M_WAKAAMA_SERVER_URI,
               (unsigned int)message.mid,
               (unsigned int)payload_len);
      }
      lwm2m_free(path);
    }
  }

  coap_free_header(&message);
}

static void log_registration_response(uint8_t *payload, uint16_t payload_len)
{
  coap_packet_t message;
  char *location;

  if (coap_parse_message(&message, payload, payload_len) != NO_ERROR) {
    return;
  }

  if ((message.code == CREATED_2_01)
      && response_matches_registration(&message)) {
    location = (message.location_path != NULL)
               ? coap_get_multi_option_as_path_string(message.location_path)
               : NULL;
    if ((location != NULL) && (location[0] != '\0')) {
      printf("[LwM2M] Registration successful: Location-Path %s\r\n",
             location);
      registration_request_pending = false;
    } else {
      printf("[LwM2M] Matching 2.01 Created has no Location-Path; "
             "registration is not confirmed\r\n");
    }
    lwm2m_free(location);
  } else if (message.code == CREATED_2_01) {
    printf("[LwM2M] RX unrelated 2.01 Created (not a matching registration response)\r\n");
  }

  coap_free_header(&message);
}

static bool response_matches_registration(const coap_packet_t *message)
{
  if (!registration_request_pending) {
    return false;
  }

  if (registration_request_token_len > 0U) {
    return (message->token_len == registration_request_token_len)
           && (memcmp(message->token,
                      registration_request_token,
                      registration_request_token_len) == 0);
  }

  return (message->type == COAP_TYPE_ACK)
         && (message->mid == registration_request_mid);
}

//arman
static void schedule_registration_update(void)
{
  lwm2m_server_t *server = lwm2m_context->serverList;
  time_t now = lwm2m_gettime();
  int result;
  while (server != NULL) {
    if ((server->shortID == APP_LWM2M_WAKAAMA_SERVER_SHORT_ID)
        && (server->status == STATE_REGISTERED)
        && (now >= server->registration)
        && ((now - server->registration) >= APP_LWM2M_WAKAAMA_UPDATE_INTERVAL_SEC)) {
      result = lwm2m_update_registration(lwm2m_context, server->shortID, false);
      if (result != COAP_NO_ERROR) {
        printf("[LwM2M] Failed to schedule registration update: %d\r\n", result);
      }
      break;
    }
    server = server->next;
  }
}

static bool ensure_transport(void)
{
  if (rx_queue == NULL) {
    rx_queue = osMessageQueueNew(2U, sizeof(lwm2m_rx_packet_t), NULL);
    if (rx_queue == NULL) {
      printf("[LwM2M] Failed to create receive queue\r\n");
      return false;
    }
  }

  if (rx_semaphore == NULL) {
    rx_semaphore = osSemaphoreNew(2U, 0U, NULL);
    if (rx_semaphore == NULL) {
      printf("[LwM2M] Failed to create receive semaphore\r\n");
      return false;
    }
  }

  if (!raw_socket_registered) {
    lwm2m_socket = app_udp_server_register_raw(APP_LWM2M_WAKAAMA_LOCAL_PORT,
                                                receive_callback);
    if (lwm2m_socket == SOCKET_INVALID_ID) {
      printf("[LwM2M] Failed to register UDP port %u\r\n",
             (unsigned int)APP_LWM2M_WAKAAMA_LOCAL_PORT);
      return false;
    }
    raw_socket_registered = true;
  }

  return true;
}

static bool start_client(void)
{
  char endpoint_name[56];
  int result;

  if (!parse_server_uri(APP_LWM2M_WAKAAMA_SERVER_URI, &server_address)) {
    printf("[LwM2M] Invalid NoSec server URI: %s\r\n",
           APP_LWM2M_WAKAAMA_SERVER_URI);
    return false;
  }

  if (!ensure_transport()) {
    return false;
  }

  security_object = get_security_object(APP_LWM2M_WAKAAMA_SERVER_SHORT_ID,
                                        APP_LWM2M_WAKAAMA_SERVER_URI,
                                        NULL,
                                        NULL,
                                        0U,
                                        false);
  server_object = get_server_object(APP_LWM2M_WAKAAMA_SERVER_SHORT_ID,
                                     "U",
                                     APP_LWM2M_WAKAAMA_SERVER_LIFETIME_SEC,
                                     false);
  device_object = get_object_device();
  water_meter_object = get_object_water_meter();
  if ((security_object == NULL)
      || (server_object == NULL)
      || (device_object == NULL)
      || (water_meter_object == NULL)) {
    printf("[LwM2M] Failed to create mandatory objects\r\n");
    stop_client();
    return false;
  }

  object_list[0]  = security_object;           // /0
  object_list[1]  = server_object;             // /1
  object_list[2]  = device_object;             // /3
  object_list[3]  = water_meter_object;        // /3424
  object_list[4]  = create_stub_object(2);     // /2  Access Control
  object_list[5]  = get_object_conn_m();       // /4  Connectivity Monitoring
  object_list[6]  = get_object_location();     // /6  Location
  object_list[7]  = get_object_conn_s();       // /7  Connectivity Statistics
  object_list[8]  = create_stub_object(10);    // /10
  object_list[9]  = create_stub_object(11);    // /11
  object_list[10] = create_stub_object(16);    // /16
  object_list[11] = create_stub_object(19);    // /19
  object_list[12] = create_stub_object(20);    // /20
  object_list[13] = create_stub_object(10262); // /10262
  object_list[14] = create_stub_object(10263); // /10263
  object_list[15] = create_stub_object(10266); // /10266

  lwm2m_context = lwm2m_init(NULL);
  if (lwm2m_context == NULL) {
    printf("[LwM2M] lwm2m_init failed\r\n");
    stop_client();
    return false;
  }
  if (!lwm2m_seed_valid) {
    stop_client();
    return false;
  }

  if (snprintf(endpoint_name,
               sizeof(endpoint_name),
               "wisun-%s",
               device_mac_string) >= (int)sizeof(endpoint_name)) {
    printf("[LwM2M] Endpoint name is too long\r\n");
    stop_client();
    return false;
  }

  result = lwm2m_configure(lwm2m_context,
                           endpoint_name,
                           NULL,
                           NULL,
                           (uint16_t)(sizeof(object_list) / sizeof(object_list[0])),
                           object_list);
  if (result != 0) {
    printf("[LwM2M] lwm2m_configure failed: %d\r\n", result);
    stop_client();
    return false;
  }

  printf("[LwM2M] Client started as %s, UDP relay endpoint %s\r\n",
         endpoint_name,
         APP_LWM2M_WAKAAMA_SERVER_URI);
  return true;
}

static void stop_client(void)
{
  registration_request_pending = false;
  registration_request_token_len = 0U;
  if (lwm2m_context != NULL) {
    lwm2m_close(lwm2m_context);
    lwm2m_context = NULL;
  }
  if (security_object != NULL) {
    clean_security_object(security_object);
    security_object = NULL;
  }
  if (server_object != NULL) {
    clean_server_object(server_object);
    server_object = NULL;
  }
  if (device_object != NULL) {
    free_object_device(device_object);
    device_object = NULL;
  }
  if (water_meter_object != NULL) {
    free_object_water_meter(water_meter_object);
    water_meter_object = NULL;
  }

  // Free the additional Anjay objects (if using object_list[16])
  if (object_list[4] != NULL) { acl_ctrl_free_object(object_list[4]); }
  if (object_list[5] != NULL) { free_object_conn_m(object_list[5]); }
  if (object_list[6] != NULL) { free_object_location(object_list[6]); }
  if (object_list[7] != NULL) { free_object_conn_s(object_list[7]); }
  for (uint16_t i = 8U; i < 16U; i++) {
    if (object_list[i] != NULL) {
      free_stub_object(object_list[i]);
    }
  }

  memset(object_list, 0, sizeof(object_list));
}

void app_lwm2m_wakaama_process(bool network_ready,
                               uint32_t *next_timeout_ms)
{
  lwm2m_rx_packet_t packet;
  time_t timeout_sec = 1;
  uint64_t now;
  int result;

  if (next_timeout_ms == NULL) {
    return;
  }
  *next_timeout_ms = UINT32_MAX;

  if (!network_ready) {
    stop_client();
    if (rx_queue != NULL) {
      (void)osMessageQueueReset(rx_queue);
    }
    return;
  }

  now = now_sec();
  if (lwm2m_context == NULL) {
    if (now < retry_after_sec) {
      *next_timeout_ms = (uint32_t)((retry_after_sec - now) * 1000U);
      return;
    }
    if (!start_client()) {
      retry_after_sec = now + 5U;
      *next_timeout_ms = 5000U;
      return;
    }
  }

  if (osMessageQueueGet(rx_queue, &packet, NULL, 0U) == osOK) {
    log_registration_response(packet.payload, packet.length);
    lwm2m_handle_packet(lwm2m_context,
                        packet.payload,
                        packet.length,
                        &session);
  }

  //arman
    schedule_registration_update();
  result = lwm2m_step(lwm2m_context, &timeout_sec);
  if (result != 0) {
    printf("[LwM2M] lwm2m_step failed: %d\r\n", result);
    stop_client();
    retry_after_sec = now + 5U;
    *next_timeout_ms = 5000U;
    return;
  }

  if (timeout_sec <= 0) {
    *next_timeout_ms = 1U;
  } else if ((uint64_t)timeout_sec > (UINT32_MAX / 1000U)) {
    *next_timeout_ms = UINT32_MAX;
  } else {
    *next_timeout_ms = (uint32_t)timeout_sec * 1000U;
  }
}

void app_lwm2m_wakaama_wait(uint32_t timeout_ms)
{
  if (rx_semaphore == NULL) {
    osDelay(timeout_ms);
    return;
  }
  (void)osSemaphoreAcquire(rx_semaphore, timeout_ms);
}

static bool receive_callback(int32_t sockid,
                             const uint8_t *payload,
                             uint16_t payload_len,
                             const sockaddr_in6_t *src_addr,
                             const sockaddr_in6_t *dst_addr)
{
  lwm2m_rx_packet_t packet;
  (void)dst_addr;

  if ((sockid != lwm2m_socket)
      || (lwm2m_context == NULL)
      || (payload == NULL)
      || (payload_len == 0U)
      || (payload_len > sizeof(packet.payload))
      || (src_addr == NULL)
      || (src_addr->sin6_family != AF_INET6)
      || (src_addr->sin6_port != server_address.sin6_port)
      || (memcmp(&src_addr->sin6_addr,
                 &server_address.sin6_addr,
                 sizeof(server_address.sin6_addr)) != 0)) {
    return false;
  }

  packet.length = payload_len;
  memcpy(packet.payload, payload, payload_len);
  if (osMessageQueuePut(rx_queue, &packet, 0U, 0U) != osOK) {
    return false;
  }
  (void)osSemaphoreRelease(rx_semaphore);
  return true;
}

#endif /* APP_LWM2M_WAKAAMA_ENABLE */
