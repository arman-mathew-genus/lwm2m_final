#ifndef OBJECT_WATER_METER_H
#define OBJECT_WATER_METER_H

#include "liblwm2m.h"

#define LWM2M_WATER_METER_OBJECT_ID 3424U

lwm2m_object_t *get_object_water_meter(void);
lwm2m_object_t *create_stub_object(uint16_t obj_id);
void free_stub_object(lwm2m_object_t *obj);
void free_object_water_meter(lwm2m_object_t *object);
void water_meter_set_volume(lwm2m_context_t *context, double volume);

#endif