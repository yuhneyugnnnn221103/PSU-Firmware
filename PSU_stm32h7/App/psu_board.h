#ifndef PSU_BOARD_H_
#define PSU_BOARD_H_

/* Chan EN (PWR_EN) cua 4 cum cua mach INA4. Khai bao trong CubeMX: 4 chan GPIO Output push-pull, muc dau = THAP,
 * dat User Label PWR_EN1..PWR_EN4 (cho ra PWR_EN1_Pin / PWR_EN1_GPIO_Port ... trong main.h).
 * Chan chua khai bao (Port = NULL) => cum do coi nhu CHUA CO phan cung: luon OFF, tu choi lenh bat (an toan). */
#include "main.h"

#ifndef PWR_EN1_Pin                  /* mach bring-up cu: chi co PWR_EN_CTRL (PB9) -> dung cho cum 1 */
#define PWR_EN1_Pin           PWR_EN_CTRL_Pin
#define PWR_EN1_GPIO_Port     PWR_EN_CTRL_GPIO_Port
#endif

#ifndef PWR_EN2_Pin
#warning "PWR_EN2 chua khai bao trong CubeMX (label PWR_EN2): cum 2 se KHONG bat duoc"
#define PWR_EN2_Pin           0u
#define PWR_EN2_GPIO_Port     ((GPIO_TypeDef *)0)
#endif
#ifndef PWR_EN3_Pin
#warning "PWR_EN3 chua khai bao trong CubeMX (label PWR_EN3): cum 3 se KHONG bat duoc"
#define PWR_EN3_Pin           0u
#define PWR_EN3_GPIO_Port     ((GPIO_TypeDef *)0)
#endif
#ifndef PWR_EN4_Pin
#warning "PWR_EN4 chua khai bao trong CubeMX (label PWR_EN4): cum 4 se KHONG bat duoc"
#define PWR_EN4_Pin           0u
#define PWR_EN4_GPIO_Port     ((GPIO_TypeDef *)0)
#endif

#endif /* PSU_BOARD_H_ */
