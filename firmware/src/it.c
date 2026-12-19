/* Interruptions système */
#include "main.h"

/* SysTick : base de temps, et détecteur de blocage. Si plus rien n'appelle wdg_kick() pendant 20 s,
 * l'adresse du code bloqué est notée (comme un plantage) avant que le chien de garde ne redémarre la carte. */
void fault_report(uint32_t *sf, uint32_t kind);
extern volatile uint32_t wdg_kick_t;
void systick_c(uint32_t *sf)
{
  HAL_IncTick();
  if (wdg_kick_t && HAL_GetTick() - wdg_kick_t > 20000u) { wdg_kick_t = 0; fault_report(sf, 4); }
}
__attribute__((naked)) void SysTick_Handler(void)
{
  __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n b systick_c\n");
}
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
  static const char *const names[] = {"HardFault", "MemManage", "BusFault", "UsageFault", "Blocage"};
  raw_puts("\r\n@ERR "); raw_puts(names[kind < 5u ? kind : 0u]);
  raw_puts(" PC="); raw_hex(sf[6]);
  raw_puts(" LR="); raw_hex(sf[5]);
  raw_puts(" CFSR="); raw_hex(SCB->CFSR);
  raw_puts(" ADDR="); raw_hex(SCB->BFAR);
  raw_puts("\r\n@ERR R0-R3,R12="); for (int i = 0; i < 5; i++) { raw_puts(" "); raw_hex(sf[i]); }
  raw_puts("\r\n@ERR pile :");                     /* adresses de retour probables (code en flash interne ou QSPI) */
  int n = 0;
  for (uint32_t *p = sf + 8; p < (uint32_t *)0x20050000u && n < 24; p++) {
    uint32_t v = *p;
    if ((v & 1u) && ((v >= 0x08000000u && v < 0x08100000u) || (v >= 0x90000000u && v < 0x91000000u))) { raw_puts(" "); raw_hex(v); n++; }
  }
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
