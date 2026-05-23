/*
 * interrupt_counter_tut_2D.c
 *
 * Exercise 2D - Two interrupt sources: Push Buttons + AXI Timer
 *
 * Behavior:
 *  - Buttons: tăng counter theo giá trị mỗi nút (giống 2C)
 *  - Timer: cứ 3 lần expire → counter tự tăng +1
 *  - LED hiển thị giá trị counter (binary)
 */

#include "xparameters.h"
#include "xgpio.h"
#include "xscugic.h"
#include "xtmrctr.h"
#include "xil_exception.h"
#include "xil_printf.h"

/* ===== Device IDs (lấy từ xparameters.h) ===== */
#define BTNS_DEVICE_ID          XPAR_AXI_GPIO_0_DEVICE_ID
#define LEDS_DEVICE_ID          XPAR_AXI_GPIO_1_DEVICE_ID
#define INTC_DEVICE_ID          XPAR_SCUGIC_SINGLE_DEVICE_ID
#define TMR_DEVICE_ID           XPAR_AXI_TIMER_0_DEVICE_ID

/* ===== Interrupt IDs ===== */
#define INTC_GPIO_INTERRUPT_ID  XPAR_FABRIC_AXI_GPIO_0_IP2INTC_IRPT_INTR
#define INTC_TMR_INTERRUPT_ID   XPAR_FABRIC_AXI_TIMER_0_INTERRUPT_INTR

/* ===== Constants ===== */
#define BTN_INT     XGPIO_IR_CH1_MASK
#define TMR_LOAD    0xF8000000     /* ≈ 0.5s với clock 100MHz */

/* ===== Instances ===== */
XGpio    BTNInst, LEDInst;
XScuGic  INTCInst;
XTmrCtr  TMRInst;

/* ===== Global variables ===== */
static int led_data;        /* Giá trị counter hiển thị lên LED */
static int btn_value;       /* Giá trị nút bấm vừa đọc */
static int tmr_count;       /* Đếm số lần Timer expire */

/* ===== Prototypes ===== */
void BTN_Intr_Handler(void *InstancePtr);
void TMR_Intr_Handler(void *data);
int  IntcInitFunction(u16 DeviceId, XTmrCtr *TmrInstancePtr, XGpio *GpioInstancePtr);
int  InterruptSystemSetup(XScuGic *XScuGicInstancePtr);

/* ============================================================ */
/* ISR cho Push Buttons (giống 2C)                              */
/* ============================================================ */
void BTN_Intr_Handler(void *InstancePtr)
{
    /* Disable interrupt tạm thời để tránh debounce */
    XGpio_InterruptDisable(&BTNInst, BTN_INT);

    /* Kiểm tra interrupt có thực sự từ GPIO không */
    if ((XGpio_InterruptGetStatus(&BTNInst) & BTN_INT) != BTN_INT) {
        return;
    }

    /* Đọc giá trị nút và cộng vào counter */
    btn_value = XGpio_DiscreteRead(&BTNInst, 1);
    led_data = led_data + btn_value;
    XGpio_DiscreteWrite(&LEDInst, 1, led_data);

    /* Clear interrupt và bật lại */
    (void)XGpio_InterruptClear(&BTNInst, BTN_INT);
    XGpio_InterruptEnable(&BTNInst, BTN_INT);
}

/* ============================================================ */
/* ISR cho Timer (mới ở 2D)                                     */
/* Tăng counter +1 sau mỗi 3 lần Timer expire                   */
/* ============================================================ */
void TMR_Intr_Handler(void *data)
{
    if (XTmrCtr_IsExpired(&TMRInst, 0)) {
        /* Dừng timer để tránh interrupt mới trong khi đang xử lý */
        XTmrCtr_Stop(&TMRInst, 0);

        tmr_count++;

        if (tmr_count == 3) {
            led_data++;
            XGpio_DiscreteWrite(&LEDInst, 1, led_data);
            tmr_count = 0;     /* Reset bộ đếm expire */
        }

        /* Khởi động lại timer */
        XTmrCtr_Reset(&TMRInst, 0);
        XTmrCtr_Start(&TMRInst, 0);
    }
}

/* ============================================================ */
/* Khởi tạo Interrupt Controller (GIC) cho cả 2 sources         */
/* ============================================================ */
int IntcInitFunction(u16 DeviceId, XTmrCtr *TmrInstancePtr, XGpio *GpioInstancePtr)
{
    XScuGic_Config *IntcConfig;
    int status;

    /* Lookup cấu hình GIC */
    IntcConfig = XScuGic_LookupConfig(DeviceId);
    status = XScuGic_CfgInitialize(&INTCInst, IntcConfig,
                                    IntcConfig->CpuBaseAddress);
    if (status != XST_SUCCESS) return XST_FAILURE;

    /* Đăng ký exception handler chung của ARM */
    status = InterruptSystemSetup(&INTCInst);
    if (status != XST_SUCCESS) return XST_FAILURE;

    /* ===== Kết nối GPIO ISR ===== */
    status = XScuGic_Connect(&INTCInst, INTC_GPIO_INTERRUPT_ID,
                             (Xil_ExceptionHandler)BTN_Intr_Handler,
                             (void *)GpioInstancePtr);
    if (status != XST_SUCCESS) return XST_FAILURE;

    /* ===== Kết nối Timer ISR (mới ở 2D) ===== */
    status = XScuGic_Connect(&INTCInst, INTC_TMR_INTERRUPT_ID,
                             (Xil_ExceptionHandler)TMR_Intr_Handler,
                             (void *)TmrInstancePtr);
    if (status != XST_SUCCESS) return XST_FAILURE;

    /* Enable interrupt tại GPIO peripheral */
    XGpio_InterruptEnable(GpioInstancePtr, BTN_INT);
    XGpio_InterruptGlobalEnable(GpioInstancePtr);

    /* Enable cả 2 interrupt tại GIC */
    XScuGic_Enable(&INTCInst, INTC_GPIO_INTERRUPT_ID);
    XScuGic_Enable(&INTCInst, INTC_TMR_INTERRUPT_ID);

    return XST_SUCCESS;
}

/* ============================================================ */
/* Đăng ký exception handler chung của ARM Cortex-A9            */
/* ============================================================ */
int InterruptSystemSetup(XScuGic *XScuGicInstancePtr)
{
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT,
        (Xil_ExceptionHandler)XScuGic_InterruptHandler,
        XScuGicInstancePtr);
    Xil_ExceptionEnable();
    return XST_SUCCESS;
}

/* ============================================================ */
/* MAIN                                                          */
/* ============================================================ */
int main(void)
{
    int status;

    /* ----- Khởi tạo LEDs ----- */
    XGpio_Initialize(&LEDInst, LEDS_DEVICE_ID);
    XGpio_SetDataDirection(&LEDInst, 1, 0x00);   /* 8 bit output */

    /* ----- Khởi tạo Buttons ----- */
    XGpio_Initialize(&BTNInst, BTNS_DEVICE_ID);
    XGpio_SetDataDirection(&BTNInst, 1, 0xFF);   /* 5 bit input */

    /* Reset trạng thái */
    led_data = 0;
    tmr_count = 0;
    XGpio_DiscreteWrite(&LEDInst, 1, led_data);

    /* ----- Khởi tạo Timer ----- */
    status = XTmrCtr_Initialize(&TMRInst, TMR_DEVICE_ID);
    if (status != XST_SUCCESS) return XST_FAILURE;

    /* Đăng ký handler riêng cho Timer */
    XTmrCtr_SetHandler(&TMRInst, TMR_Intr_Handler, &TMRInst);

    /* Cấu hình Timer:
     *  - Load value: TMR_LOAD (sẽ đếm xuống từ giá trị này)
     *  - Options: bật interrupt + auto reload + đếm xuống
     */
    XTmrCtr_SetResetValue(&TMRInst, 0, TMR_LOAD);
    XTmrCtr_SetOptions(&TMRInst, 0,
                       XTC_INT_MODE_OPTION      /* Bật interrupt khi expire */
                       | XTC_AUTO_RELOAD_OPTION /* Tự reload sau expire */
                       | XTC_DOWN_COUNT_OPTION);/* Đếm xuống */

    /* ----- Khởi tạo Interrupt Controller cho cả Buttons + Timer ----- */
    status = IntcInitFunction(INTC_DEVICE_ID, &TMRInst, &BTNInst);
    if (status != XST_SUCCESS) return XST_FAILURE;

    /* Bắt đầu Timer */
    XTmrCtr_Start(&TMRInst, 0);

    xil_printf("Tutorial 2D ready. Timer + Buttons active.\r\n");

    /* Main loop chờ interrupt */
    while (1) {}

    return 0;
}
