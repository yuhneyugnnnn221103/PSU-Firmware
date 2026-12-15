#pragma once
/* Ban gia toi thieu cua main.h/HAL de bien dich safety.c tren host (nhanh INA4: 4 chan EN rieng) */
#include <stdint.h>
#include <stdbool.h>
typedef struct { volatile uint32_t BSRR; } GPIO_TypeDef;
extern GPIO_TypeDef fake_en[4];
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1 } GPIO_PinState;
#define PWR_EN1_Pin        ((uint16_t)0x0004u)
#define PWR_EN1_GPIO_Port  (&fake_en[0])
#define PWR_EN2_Pin        ((uint16_t)0x0004u)
#define PWR_EN2_GPIO_Port  (&fake_en[1])
#define PWR_EN3_Pin        ((uint16_t)0x0004u)
#define PWR_EN3_GPIO_Port  (&fake_en[2])
#define PWR_EN4_Pin        ((uint16_t)0x0004u)
#define PWR_EN4_GPIO_Port  (&fake_en[3])
uint32_t HAL_GetTick(void);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState st);
