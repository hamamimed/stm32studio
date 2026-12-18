/* Interruptions système */
#include "main.h"

void SysTick_Handler(void)   { HAL_IncTick(); }
void NMI_Handler(void)       {}

/* ---------- fautes : message sur le port série puis LD1 clignote ---------- */
static void raw_puts(const char *s)
{
  while (*s) { while (!(USART1->ISR & USART_ISR_TXE)) {} USART1->TDR = (uint8_t)*s++; }
}
static void raw_hex(uint32_t v)
{
  char b[11] = "0x00000000";
  for (int i = 0; i < 8; i++) { uint32_t d = (v >> (28 - 4 * i)) & 15u; b[2 + i] = (char)(d < 10 ? '0' + d : 'A' + d - 10); }
  raw_puts(b);
}
void fault_report(uint32_t *sf, uint32_t kind)
{
  static const char *const names[] = {"HardFault", "MemManage", "BusFault", "UsageFault"};
  raw_puts("\r\n@ERR "); raw_puts(names[kind & 3u]);
  raw_puts(" PC="); raw_hex(sf[6]);
  raw_puts(" LR="); raw_hex(sf[5]);
  raw_puts(" CFSR="); raw_hex(SCB->CFSR);
  raw_puts(" ADDR="); raw_hex(SCB->BFAR);
  raw_puts("\r\n");
  /* trace conservée en RAM : au redémarrage, fw2_init passe en mode sans échec et l'affiche */
  if (crash_rec.magic == CRASH_MAGIC && crash_rec.count >= 3) Error_Handler();   /* boucle : on s'arrête là */
  crash_rec.count = crash_rec.magic == CRASH_MAGIC ? crash_rec.count + 1 : 1;
  crash_rec.magic = CRASH_MAGIC; crash_rec.kind = kind; crash_rec.pc = sf[6]; crash_rec.lr = sf[5];
  crash_rec.cfsr = SCB->CFSR; crash_rec.addr = SCB->BFAR; crash_rec.stage = boot_stage;
  for (volatile uint32_t i = 0; i < 2000000u; i++) {}
  NVIC_SystemReset();
}
#define FAULT(name, k) \
  __attribute__((naked)) void name(void) { \
    __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n mov r1, #" #k "\n b fault_report\n"); }
FAULT(HardFault_Handler, 0)
FAULT(MemManage_Handler, 1)
FAULT(BusFault_Handler, 2)
FAULT(UsageFault_Handler, 3)

void SVC_Handler(void)       {}
void DebugMon_Handler(void)  {}
void PendSV_Handler(void)    {}
