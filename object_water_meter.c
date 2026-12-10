#include "object_water_meter.h"
#include <string.h>
#include "liblwm2m.h"

#define RES_CUMULATED_WATER_VOLUME 1U

static double s_cumulated_volume = 0.0;

static uint8_t prv_water_read(lwm2m_context_t *contextP,
                              uint16_t instanceId,
                              int *numDataP,
                              lwm2m_data_t **dataArrayP,
                              lwm2m_object_t *objectP)
{
  (void)contextP;
  (void)objectP;

  if (instanceId != 0U) {
    return COAP_404_NOT_FOUND;
  }

  // When server reads /3424/0, return resource 1 (/3424/0/1)
  if (*numDataP == 0) {
    *dataArrayP = lwm2m_data_new(1);
    if (*dataArrayP == NULL) {
      return COAP_500_INTERNAL_SERVER_ERROR;
    }
    *numDataP = 1;
    (*dataArrayP)[0].id = RES_CUMULATED_WATER_VOLUME;
  }

  for (int i = 0; i < *numDataP; i++) {
    if ((*dataArrayP)[i].id == RES_CUMULATED_WATER_VOLUME) {
      lwm2m_data_encode_float(s_cumulated_volume, (*dataArrayP) + i);
    } else {
      return COAP_404_NOT_FOUND;
    }
  }

  return COAP_205_CONTENT;
}

lwm2m_object_t *get_object_water_meter(void)
{
  lwm2m_object_t *obj = (lwm2m_object_t *)lwm2m_malloc(sizeof(lwm2m_object_t));
  if (obj == NULL) {
    return NULL;
  }
  memset(obj, 0, sizeof(lwm2m_object_t));

  obj->objID = LWM2M_WATER_METER_OBJECT_ID;
  obj->instanceList = (lwm2m_list_t *)lwm2m_malloc(sizeof(lwm2m_list_t));
  if (obj->instanceList == NULL) {
    lwm2m_free(obj);
    return NULL;
  }
  memset(obj->instanceList, 0, sizeof(lwm2m_list_t)); // Instance ID = 0

  obj->readFunc = prv_water_read;
  return obj;
}

void free_object_water_meter(lwm2m_object_t *object)
{
  if (object != NULL) {
    lwm2m_free(object->instanceList);
    lwm2m_free(object);
  }
}

void water_meter_set_volume(lwm2m_context_t *context, double volume)
{
  s_cumulated_volume = volume;
  if (context != NULL) {
    lwm2m_uri_t uri;
    lwm2m_stringToUri("/3424/0/1", 9, &uri);
    lwm2m_resource_value_changed(context, &uri);
  }
}

/* --------------------------------------------------------------------------
 * Generic stub helper for additional Anjay objects (/10, /11, /16, /19, /20,
 * /10262, /10263, /10266)
 * -------------------------------------------------------------------------- */
static uint8_t prv_stub_read(lwm2m_context_t *contextP,
                             uint16_t instanceId,
                             int *numDataP,
                             lwm2m_data_t **dataArrayP,
                             lwm2m_object_t *objectP)
{
  (void)contextP;
  (void)dataArrayP;
  (void)objectP;

  if (instanceId != 0U) {
    return COAP_404_NOT_FOUND;
  }
  if (*numDataP == 0) {
    return COAP_205_CONTENT;
  }
  return COAP_404_NOT_FOUND;
}

lwm2m_object_t *create_stub_object(uint16_t obj_id)
{
  lwm2m_object_t *obj = (lwm2m_object_t *)lwm2m_malloc(sizeof(lwm2m_object_t));
  if (obj == NULL) {
    return NULL;
  }
  memset(obj, 0, sizeof(lwm2m_object_t));

  obj->objID = obj_id;
  obj->instanceList = (lwm2m_list_t *)lwm2m_malloc(sizeof(lwm2m_list_t));
  if (obj->instanceList == NULL) {
    lwm2m_free(obj);
    return NULL;
  }
  memset(obj->instanceList, 0, sizeof(lwm2m_list_t)); // Instance /0
  obj->readFunc = prv_stub_read;
  return obj;
}

void free_stub_object(lwm2m_object_t *obj)
{
  if (obj != NULL) {
    lwm2m_free(obj->instanceList);
    lwm2m_free(obj);
  }
}