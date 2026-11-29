# Đồ án MFBIA – Kế hoạch phân công & BOM

Ngày lập: 30/10/2026 · Cập nhật 05/11: giá thật STM32G431KBT6 131k, mua 1 chip; MCP6022 gói 10 con 53k · **Cập nhật 14/11: sửa kiến trúc, phân chân, BOM và an toàn cho khớp PCB `BIA_FrontEnd` (bản KiCad 09/11)** · **Cập nhật 14/11 (lần 2): BOM theo hóa đơn Thegioiic số 651246 và đơn chip đặt từ Trung Quốc; nguồn là pin 2 × 18650**

## Tổng quan

Nhóm 3 người làm máy đo thành phần cơ thể bằng trở kháng điện sinh học đa tần số (MFBIA), đo **tay–tay**, ra % mỡ, khối mỡ (FM), khối không mỡ (FFM), khối cơ ước tính và tổng nước cơ thể (TBW). **Hạn chót 30/11/2026**, còn đúng 4 tuần rưỡi. Ngân sách **1 triệu VNĐ**; Chi phí khoảng **585 nghìn**: đã mua hoặc đã đặt khoảng 430, phần còn lại khoảng 155 (xem mục BOM), còn dư khoảng 415 nghìn.

Giả định đang dùng (sửa nếu sai):

- Raspberry Pi + màn SPI 3.5" ILI9486/XPT2046 đã có; UI LVGL đã có khung (Đo, WiFi, hiệu chuẩn cảm ứng).
- Chip STM32G431KBT6 (LQFP32) hàn trên PCB tự thiết kế `BIA_FrontEnd` (2 lớp, 65 × 60 mm) cùng mạch analog; firmware viết thẳng lên thanh ghi, không dùng HAL.
- Pi chỉ nhận kết quả từ STM32 qua UART, tính toán và hiển thị.
- 4 điện cực chạm ngón tay làm từ dải niken (có sẵn) gắn trên mặt vỏ in 3D, phủ thêm miếng gel dẫn điện dùng lại được để giảm trở kháng tiếp xúc: mỗi tay ngón trỏ đặt lên cực bơm dòng, ngón giữa lên cực đo áp. Nối thẳng vào J2 bằng dây ngắn trong vỏ, không cần cáp dài. Bỏ điện cực dán dùng 1 lần.
- Cân nặng, chiều cao, tuổi, giới tính nhập tay trên màn cảm ứng.
- Nguồn: pin 2 × 18650 nối tiếp → mạch giảm áp XL4005 chỉnh ra 5 V → PCB (J1); PCB cấp lại 5 V cho Pi (J3). Sạc pin bằng mạch sạc Type-C 2S. (Suy ra từ hóa đơn và file 3D; sơ đồ đấu nối phần pin chưa có trong KiCad.)
- Breadboard, máy hàn, oscilloscope, đồng hồ vạn năng mượn lab hoặc đã có; có máy in 3D và nhựa để tự in vỏ.

## Kiến trúc hệ thống

**STM32G431KBT6 tự phát sóng sin bằng DAC và đọc 2 kênh bằng 2 ADC lấy mẫu đồng thời**, đặt chung trên một PCB với mạch analog. Không dùng chip AD5933: rẻ hơn, đo 4 cực thật, và nhóm kiểm soát được toàn bộ xử lý tín hiệu.

![Sơ đồ khối](so-do-khoi.png)

Các khối (tên linh kiện theo schematic `BIA_FrontEnd.kicad_sch`):

1. **Điểm giữa VMID = 1,65 V:** chia áp R5/R6 (10 kΩ) từ +3V3A, đệm bằng U1A (MCP6022). Mọi tín hiệu analog dao động quanh VMID vì mạch chỉ có nguồn đơn 3,3 V.
2. **Phát sóng:** timer kích DAC (PA4) qua DMA đọc bảng sin → lọc RC R7 1 kΩ / C32 820 pF (cắt ≈ 194 kHz) → đệm U1B → nguồn dòng Howland U2A với R1–R4 = 4,7 kΩ 0,1% → hai tụ 10 µF nối tiếp (C35, C36) → cực I+. Dòng ra = (V_DAC − VMID) / 4,7 kΩ; muốn 200 µA RMS thì DAC cần biên độ 1,33 V đỉnh.
3. **Kênh dòng:** dòng về từ cực I− đi qua Rref = R9 1 kΩ 0,1% xuống VMID. Áp trên Rref được U2B (MCP6022, khuếch đại không đảo R16 10 kΩ / R17 4,99 kΩ, **G2 = 3,004**) đưa qua R18 100 Ω / C39 1 nF vào PA1 (ADC2).
4. **Kênh áp cơ thể:** cực V+ / V− → R10 / R11 1 kΩ nối tiếp, R12 / R13 1 MΩ phân cực về VMID, kẹp BAT54S (D3, D4) → INA1 = **AD8226** (RG = R14 24,9 kΩ, **G1 = 1 + 49,4k / 24,9k = 2,984**, chân REF = VMID) → R15 100 Ω / C38 1 nF → PA0 (ADC1). Hai lối vào ADC có kẹp BAT54S (D5, D6).
5. **Xử lý (STM32):** cùng timer kích cả DAC và ADC nên mẫu đồng bộ với sóng phát; lấy N chu kỳ trọn vẹn rồi tính DFT 1 điểm tại tần số phát cho cả 2 kênh.
6. **Giao tiếp:** STM32 gửi R, Xc từng tần số cho Pi qua UART (J5 ↔ GPIO14/15 của Pi, không đụng SPI của màn hình). Pi tính công thức, hiển thị LVGL, lưu lịch sử.
7. **Nguồn:** pin 2 × 18650 → XL4005 (5 V) → J1 → cầu chì tự phục hồi F1 (schematic ghi 3 A, đã mua loại 2,5 A) → Schottky chống ngược D1 → TVS D2 + tụ 470 µF → ferrite FB1 → J3 cấp cho Pi. AMS1117-3.3 (U4) tạo +3V3 cho MCU; ferrite FB2 tách ra +3V3A cho phần analog và VDDA.

Trở kháng tính bằng tỉ số 2 kênh, nên sai số biên độ và pha của DAC, lọc RC và nguồn dòng tự triệt tiêu:

```
Z = Rref × (V1 / G1) / (V2 / G2)      (V1, V2 là số phức từ DFT; Rref = 1 kΩ, G1 = 2,984, G2 = 3,004)
```

```
R = Re(Z),   Xc = −Im(Z)
```

**Khác kế hoạch cũ:** hai kênh không còn dùng 2 INA128 giống nhau mà là AD8226 (kênh áp) và MCP6022 (kênh dòng), nên độ trễ pha của hai kênh **không** tự triệt tiêu. Phải hiệu chuẩn tỉ số biên độ và độ lệch pha ở từng tần số (5 / 50 / 100 kHz) bằng điện trở chuẩn 0,1% gắn vào J2, rồi firmware bù lại.

**Không cần chip ADC riêng:** ADC trong STM32G431 đủ cho đồ án này.

- **Tốc độ:** ~4 MSPS, tức khoảng 40 mẫu mỗi chu kỳ ở 100 kHz; DFT 1 điểm chỉ cần thành phần ở đúng tần số phát nên chừng đó là đủ. Cho ADC chạy nhanh hơn DAC vài lần để DFT loại được thành phần phụ do sóng bậc thang của DAC.
- **Đồng thời:** ADC1 và ADC2 chạy chế độ dual nên 2 kênh lấy mẫu cùng một thời điểm, không lệch pha do đọc trước đọc sau. Điều này quan trọng vì Xc tính từ độ lệch pha nhỏ.
- **Độ phân giải:** 12-bit (~0,8 mV mỗi bước), nhưng mỗi lần đo lấy trung bình hàng chục nghìn mẫu qua nhiều chu kỳ; nhiễu ngẫu nhiên giảm theo căn bậc hai số mẫu nên kết quả mịn hơn nhiều so với 12-bit thô.
- **Biên độ:** 200 µA RMS qua cơ thể ~500 Ω cho 0,1 V RMS, AD8226 nhân 2,984 thành ~0,30 V RMS; trên Rref 1 kΩ là 0,2 V RMS, nhân 3,004 thành ~0,60 V RMS (0,85 V đỉnh). Cả hai dao động quanh 1,65 V nên nằm trong dải 0–3,3 V của ADC. Đây là số tính, cần đo thật.
- **Giới hạn tải của Howland:** theo `BIA_FrontEnd/README.md`, ở 200 µA tổng trở cơ thể + điện cực phải dưới khoảng 3 kΩ; điện cực khô hoặc nhỏ ở 5 kHz có thể vượt, khi đó giảm dòng ở 5 kHz.
- **Khi nào mới cần ADC ngoài:** vi điều khiển có ADC chậm hoặc không đọc 2 kênh cùng lúc được, hoặc muốn đo trên 100 kHz với sai số rất nhỏ. ADC 16-bit tốc độ cao thường từ vài trăm nghìn trở lên, vượt ngân sách.
- **Kiểm chứng:** trước 15/11, đo trên điện trở chuẩn và mẫu RC; sai số dưới 2% là đạt.

**Chip: STM32G431KBT6** (32 chân, 128 KB flash, 32 KB RAM, vỏ LQFP hàn tay được). Code thanh ghi chỉ khoảng 5–10 KB nên K6U6 (32 KB flash) cũng chạy được, nhưng vỏ QFN khó hàn tay.

Phân chân theo schematic (README của `BIA_FrontEnd` đã đối chiếu với datasheet DS12589 Rev 6):

| Chức năng | Chân (số chân LQFP32) | Net |
| --- | --- | --- |
| DAC phát sin | PA4 (9), DAC1_OUT1 | DAC_OUT |
| ADC1 đọc kênh áp cơ thể (AD8226) | PA0 (5), ADC12_IN1 | ADC_BODY |
| ADC2 đọc kênh dòng (áp trên Rref) | PA1 (6), ADC12_IN2 | ADC_CUR |
| UART nối Pi (J5: TX, RX, GND) | PA9 (19) TX / PA10 (20) RX, USART1 | UART_TX / UART_RX |
| Nạp, debug SWD (J4: 3V3, SWCLK, GND, SWDIO, NRST) | PA13 (23) / PA14 (24) + PG10-NRST (4) | SWDIO / SWCLK / NRST |
| Thạch anh 8 MHz (Y1, tụ C18 / C19 20 pF) | PF0 (2) / PF1 (3) | OSC_IN / OSC_OUT |
| BOOT0 | PB8 (31), kéo xuống đất qua R20 10 kΩ | BOOT0 |
| Nguồn | VDD (1, 17) = +3V3; VDDA/VREF+ (15) = +3V3A; VSS (16, 32), VSSA (14) | |

Các chân còn lại để trống. Lưu ý firmware: kênh ADC là IN1 và IN2 (không phải IN0 / IN1); bật `PWR_CR3.UCPD1_DBDIS = 1`; BOOT0 trên PB8 chỉ đúng khi bit tùy chọn nSWBOOT0 còn mặc định.

Thạch anh 8 MHz có trên PCB nhưng không bắt buộc dùng: DAC và ADC chạy chung một đồng hồ nên sai số tần số của dao động nội không ảnh hưởng kết quả.

**Firmware không HAL:** header CMSIS `stm32g431xx.h` + file startup + linker script lấy từ gói STM32CubeG4; biên dịch bằng `arm-none-eabi-gcc` + Makefile; nạp và debug bằng ST-Link qua OpenOCD. Thứ tự viết driver:

1. Clock (lên 170 MHz)
2. GPIO
3. UART
4. Timer
5. DAC + DMA
6. ADC dual mode + DMA
7. Hiệu chuẩn ADC

**PCB `BIA_FrontEnd`** (file trong `Body Composition Analyzer/BIA_FrontEnd/`, gerber trong `fab/`): 2 lớp, **65 × 60 mm**, 4 lỗ M3 ở góc, toàn bộ linh kiện ở mặt trên, điện trở và tụ cỡ 0805 hàn tay.

- **Khối nguồn** (dải trên): J1 5 V vào, F1, D1, D2, C1 / C2 470 µF, FB1, J3 5 V ra Pi, U4 AMS1117-3.3 (tụ ra C4 22 µF), FB2 → +3V3A.
- **Khối MCU** (bên trái): U5 STM32G431KBT6, tụ lọc từng chân nguồn, Y1 8 MHz, nút RESET SW1, J4 SWD, J5 UART.
- **Khối analog** (bên phải): U1, U2 (MCP6022), INA1 (AD8226), Rref R9, kẹp D3–D6, điểm đo TP1 (VIN_BUF), TP2 (VL), TP3 (VA); J2 cọc vặn 4 chân cho điện cực (1 = I+, 2 = V+, 3 = V−, 4 = I−) ở cạnh dưới.
- **Đất:** GND (số) và GNDA (analog) đổ đồng riêng trên cả 2 lớp, chỉ nối nhau tại net-tie NT1. Chỉ có +3V3, +3V3A, ADC_BODY, ADC_CUR, DAC_OUT đi qua khe chia.
- Cọc vặn J1 / J2 / J3 bước 5,00 mm. Đi dây tự động bằng Freerouting, DRC 0 lỗi; đường dây chưa tinh chỉnh tay.

Thuật toán thành phần cơ thể (hệ số khởi đầu lấy từ công thức tay–chân đã công bố, sau đó **fit lại cho đo tay–tay** bằng dữ liệu so với máy tham chiếu):

```
FFM = a × H² / R50 + b × W + c × Xc50 + d × Sex + e
```

- FM = W − FFM; %BF = FM / W × 100.
- Khởi đầu: Kyle 2001 (a = 0,518; b = 0,231; c = 0,130; d = 4,229; e = −4,104; nam = 1). Khối cơ xương: Janssen 2000. Cả hai là hệ số nhớ lại, cần đối chiếu bài gốc trước khi dùng.
- 5 kHz ≈ nước ngoại bào, 100 kHz ≈ tổng nước; tỉ số hai giá trị này cho ECW/TBW.

## Phân công

A nhận toàn bộ phần code và vỏ in 3D; B làm mạch và PCB; C lo mua hàng, điện cực, kiểm thử và báo cáo. Điểm gặp nhau: A và B chốt phân chân STM32 trước 4/11 để B vẽ schematic; giao thức UART do A tự quyết.

| Thành viên | Mảng chính | Việc cụ thể | Bàn giao | Hỗ trợ |
| --- | --- | --- | --- | --- |
| A – (tên) | Code + vỏ in 3D | Firmware STM32 viết thanh ghi (clock, GPIO, UART, timer, DAC + DMA, ADC dual + DMA, DFT, hiệu chuẩn); code Pi đọc UART, công thức FFM/FM/TBW, fit hệ số; hoàn thiện UI LVGL (nhập thông tin, đang đo, kết quả, lịch sử); thiết kế và in vỏ theo kích thước PCB | Firmware + Makefile; app `mfbia-ui` tự khởi động; file vỏ STL | Kiểm tra phân chân MCU trên schematic |
| B – (tên) | Mạch analog + PCB | Mô phỏng Howland, lọc RC, kênh áp AD8226 và kênh dòng MCP6022 (LTspice); ráp breadboard front-end + STM32 trên mạch chuyển LQFP32; vẽ schematic toàn bộ, layout PCB 2 lớp, gửi đặt mạch trước 12/11; hàn ráp, đo kiểm từng khối | File KiCad; PCB đã hàn chạy được; số đo dòng bơm thật | Viết phần phần cứng trong báo cáo |
| C – (tên) | Mua hàng, điện cực, kiểm thử, báo cáo | Đặt toàn bộ linh kiện trước 1/11, theo dõi chi tiêu; làm mẫu RC giả cơ thể, cáp + điện cực; đo dòng bơm và kiểm tra an toàn cùng B; viết quy trình đo + phiếu đồng ý; liên hệ máy tham chiếu; khung báo cáo, lý thuyết BIA, tổng hợp báo cáo và slide | Bảng chi tiêu; bộ cáp điện cực; quy trình đo; báo cáo + slide | Hàn ráp PCB cùng B |

Việc chung cả nhóm: họp 30 phút mỗi tuần, mỗi người viết phần báo cáo của mảng mình, cùng đi đo tình nguyện viên tuần cuối.

## Tiến độ

Hai mốc không được trễ: **gửi đặt PCB trước 12/11** và **máy trên PCB đo được trên người trước 22/11**, để còn 1 tuần đo tình nguyện viên và hoàn thiện báo cáo.

![Tiến độ](tien-do.png)

Nếu PCB về trễ quá 20/11, demo bằng breadboard + STM32 trên mạch chuyển (đã ráp từ tuần đầu) và ghi PCB vào phần hướng phát triển.

## BOM

Tổng khoảng **585 nghìn VNĐ** trên ngân sách 1 triệu: đã mua hoặc đã đặt khoảng 430 nghìn (2 đơn dưới đây, BAT54S và PCB), còn lại khoảng 155 nghìn.

### Đã mua 1: Thegioiic, đơn 651246 (mua 10/11, đã giao) — 204.300 đ chưa VAT

Hóa đơn gốc: `Body Composition Analyzer/Thegioiic.com.pdf`.

| Nhóm | Món (số lượng) | Thành tiền (đ) | Dùng cho |
| --- | --- | --- | --- |
| Nguồn pin | Đế pin 2 × 18650 dán (1) 18.240; mạch sạc tăng áp Type-C 2S/3S 15 W (1) 21.660; mạch giảm áp XL4005 5 A (1) 30.780 | 70.680 | Pin → 5 V vào J1 |
| Nguồn và bảo vệ trên PCB | Tụ nhôm dán 470 µF 16 V (2) 3.420; tụ nhôm dán 22 µF 16 V (5) 4.560; AMS1117-3.3 (1) 3.990; SMBJ6.8A (5) 4.560; MBRS320T1G (1) 2.280; cầu chì tự phục hồi MF-MSMF250/16 2,5 A (1) 3.420 | 22.230 | C1, C2, C4, U4, D2, D1, F1 |
| Điện trở 0805 1% | 4,7 kΩ, 5,1 kΩ, 47 kΩ, 1 MΩ, 24,9 kΩ (mỗi loại 50 con, 4.750) | 23.750 | R1–R4, R17, R8, R12 / R13, R14 |
| Tụ gốm 0805 | 10 µF (10) 5.700; 10 pF (20) 5.700; 20 pF (20) 5.700; 820 pF (20) 4.340; 1 nF (20) 6.840; 1 µF (20) 7.980; 4,7 µF (10) 7.980 | 44.240 | C3 / C5 / C30 / C35 / C36, C33, C18 / C19, C32, C38 / C39, C17, C14 |
| Thạch anh | 8 MHz HC49-S dán (1) | 2.508 | Y1 |
| Đầu nối, nút nhấn | Nút nhấn 4 × 4 mm (10) 5.700; domino KF128-2 5 mm (2) 5.700; đầu XH2.54 3 chân (20) 6.380; hàng rào cái 40 chân (1) 2.622; đầu cos 6,3 mm (10) 6.270 | 26.672 | SW1, J1 / J3, J5, nối dây |
| Khác | LM324N DIP (2) 5.700; pin 9 V (1) 8.500 | 14.200 | Thử mạch trên breadboard |
|  | **Tổng theo hóa đơn** (các dòng cộng lại 204.280, cửa hàng làm tròn) | **204.300** |  |

### Đã mua 2: chip đặt từ Trung Quốc — 27,90 tệ, khoảng 103 nghìn

| Linh kiện | SL | Thành tiền cho 2 con (tệ) | Dùng cho |
| --- | --- | --- | --- |
| STM32G431KBT6TR (LQFP32) | 2 | 15,82 | U5 + 1 con dự phòng |
| AD8226BRZ (SOIC-8) | 2 | 5,79 | INA1 + 1 con dự phòng |
| MCP6022T-I/SN (SOIC-8) | 2 | 6,29 | U1, U2 (không có con dự phòng) |
|  | **Tổng** | **27,90** |  |

Quy đổi theo tỉ giá giả định khoảng 3.700 đ/tệ; chưa tính phí vận chuyển.

### Còn phải mua hoặc đã có sẵn (giá ước lượng, trừ PCB)

| # | Linh kiện | Ước lượng (nghìn đ) | Dùng để |
| --- | --- | --- | --- |
| 1a | BAT54S_KL4, 20 con (đã mua, giá thật) | 20,9 | D3–D6 |
| 1b | Trở, tụ 0805 nhóm có sẵn: 1 kΩ (R7, R9–R11), 10 kΩ × 4, 100 Ω × 2; 100 nF × 8, 10 nF. Tính theo đơn giá hóa đơn Thegioiic (trở 4.750 đ / 50 con, tụ 5.700 đ / 20 con) | 26 | PCB |
| 1c | Ferrite FB1 (≥ 3 A, 1206) và FB2 (600 Ω, 0603) — **món duy nhất còn thiếu trên PCB** | 10 | Lọc nguồn Pi và +3V3A |
| 2 | Mạch chuyển LQFP32 → DIP (2) | 20 | Chạy STM32 trên breadboard |
| 3 | Mạch nạp ST-Link V2 | 60 | Nạp và debug qua SWD |
| 4 | Miếng gel dẫn điện dùng lại được (tấm hydrogel 2 mặt thay thế cho máy massage xung, hoặc 1 chai gel siêu âm); dải niken có sẵn | 40 | Phủ lên 4 miếng niken chạm ngón tay |
| 5 | Dây nối ngắn từ miếng niken tới J2 trong vỏ (có sẵn) | 0 | Thay cáp shield 3 m |
| 6 | PCB 2 lớp 65 × 60 mm, 10 tấm — **đã đặt** (giá thật) | 100 | Mạch chính |
| 7 | Nhựa in 3D (tự có) | 0 | Vỏ hộp |
|  | **Tổng** | **277** |  |

Pin 18650 (2 viên) không có trong hóa đơn; nếu chưa có thì phải mua thêm. Raspberry Pi, màn 3.5" và thẻ nhớ đã có.

### Linh kiện đã mua lệch so với schematic

- **R1–R4 (Howland) và R14 (RG) là loại 1%**, schematic ghi 0,1%. Kết quả đo không bị ảnh hưởng trực tiếp vì dòng được đo qua Rref và tỉ số hai kênh được hiệu chuẩn; nhưng trở kháng ra của nguồn dòng Howland sẽ thấp hơn. Nên đo chọn 4 con 4,7 kΩ gần nhau nhất trong 50 con.
- **R17 mua 5,1 kΩ**, schematic ghi 4,99 kΩ: nếu hàn 5,1 kΩ thì G2 = 1 + 10k / 5,1k = **2,961** (không phải 3,004). Firmware lấy G2 theo giá trị hiệu chuẩn.
- **Rref (R9) 1 kΩ lấy từ linh kiện có sẵn.** Đây là con duy nhất quyết định độ chính xác tuyệt đối; nếu không phải loại 0,1% thì phải hiệu chuẩn bằng điện trở chuẩn đã đo.
- **F1 là 2,5 A** (schematic ghi 3 A): kiểm tra dòng thật của Pi + màn hình.
- **C4 là tụ nhôm 22 µF** (khớp footprint trên PCB; datasheet AMS1117 khuyên tantalum, cần kiểm tra ổn định khi cấp nguồn lần đầu).
- Bỏ gói MCP6022 10 con (53 nghìn) trong kế hoạch cũ; chỉ có đúng 2 con MCP6022 nên hàn cẩn thận.

## An toàn điện

Dòng bơm qua người giữ **~200 µA RMS ở mọi tần số** và không bao giờ vượt 500 µA kể cả khi mạch lỗi. Mức 500 µA là giới hạn IEC 60601-1 cho dòng phụ qua bệnh nhân ở 5 kHz (nhớ lại, cần tra chuẩn khi viết báo cáo).

- [ ] Dòng bơm do mạch quyết định: I = (V_DAC − VMID) / 4,7 kΩ. DAC hết thang (lệch 1,65 V) cho tối đa 351 µA đỉnh, tức 248 µA RMS với sóng sin — dưới 500 µA. Đây là số tính; khi U2 lỗi hoặc tự dao động, dòng xoay chiều có thể lên tới khoảng 0,7 mA đỉnh (hai nhánh R1, R2 cùng chiều), nên phải đo thật và kiểm tra Howland ổn định (C33 đang để trống).
- [ ] Chặn DC: cực I+ đi qua 2 tụ 10 µF nối tiếp (C35, C36; hỏng 1 tụ vẫn còn 1). **Khác kế hoạch cũ: V+, V−, I− không có tụ nối tiếp** — V+ / V− qua 1 kΩ và phân cực 1 MΩ về VMID, I− qua Rref 1 kΩ về VMID. Bình thường cả 4 cực cùng ở mức VMID nên không có dòng DC; nhóm cần quyết định chấp nhận hay thêm tụ ở bản sau.
- [ ] Firmware khởi động với DAC tắt; chỉ bật sóng khi Pi gửi lệnh đo, tự tắt sau mỗi lần đo.
- [ ] Chỉ đo khi cả hệ chạy pin, đã rút cáp sạc Type-C; không cắm adapter lưới điện, không nối laptop đang cắm sạc hay ST-Link vào mạch khi đang đo người.
- [ ] Đo dòng bơm thật bằng oscilloscope trên điện trở 1 kΩ trước khi thử trên người.
- [ ] Không đo người có máy tạo nhịp hay thiết bị cấy ghép điện tử, phụ nữ có thai; ghi vào phiếu đồng ý của tình nguyện viên.

## Rủi ro

Rủi ro lớn nhất là thời gian: 4 tuần rưỡi cho cả firmware không HAL lẫn PCB. Làm 50 kHz chạy đúng trước, sau đó mới thêm 5 và 100 kHz.

| Rủi ro | Dấu hiệu sớm | Cách xử lý |
| --- | --- | --- |
| PCB về trễ | Chưa gửi đặt mạch trước 12/11, hoặc chưa nhận hàng 20/11 | Đặt xưởng trong nước hoặc JLCPCB giao nhanh; demo bằng breadboard + mạch chuyển |
| Hàn hỏng chip LQFP32 hoặc mạch không lên | ST-Link không nhận chip sau khi hàn | Hàn và kiểm tra phần nguồn + MCU + SWD trước, rồi mới hàn phần analog; B tập hàn LQFP32 trên mạch chuyển trước; đã có 1 chip STM32 dự phòng |
| Driver không HAL tốn thời gian hơn dự kiến | Đến 9/11 chưa có UART + timer chạy | Dùng CubeMX chỉ để xem cây clock, đối chiếu thư viện LL của ST khi viết thanh ghi |
| Sai số đo lớn trên điện trở chuẩn | Sai > 2% vào 15/11 | Tăng số chu kỳ lấy trung bình; hiệu chuẩn theo từng tần số; kiểm tra 2 ADC lấy mẫu đúng cùng lúc |
| Sin 100 kHz từ DAC méo | Pha nhảy, sai lệch tăng theo tần số | Lọc RC chặt hơn; bỏ 100 kHz, dùng 5 và 50 kHz |
| Công thức tay–tay lệch nhiều so với máy tham chiếu | Sai %BF > 5 điểm | Fit lại hệ số trên dữ liệu nhóm, báo cáo sai số theo Bland–Altman |
| Vượt ngân sách | Tổng giá thật > 1 triệu | Mượn ST-Link lab, bỏ thạch anh |
| Sơ đồ chân AD8226 trên schematic chưa đối chiếu datasheet (vẽ bằng ký hiệu AD8421) | – | Đối chiếu datasheet AD8226 trước khi hàn; sai thì phải sửa PCB |
| AD8226 không đủ dải vào/ra hoặc CMRR kém ở 100 kHz khi chạy nguồn đơn 3,3 V | Sóng ra bị cắt, sai số tăng mạnh ở 100 kHz | Xem đồ thị dải vào/ra ở Vs = 3,3 V, G = 3, REF = 1,65 V; hiệu chuẩn theo tần số; bỏ 100 kHz |
| Pi bị sụt áp: D1 rơi khoảng 0,45 V ở 3 A nên Pi chỉ nhận khoảng 4,5 V | Pi báo under-voltage | Cấp Pi trước D1, hoặc thay D1 bằng P-MOSFET chống ngược |
| Howland hết biên độ khi điện cực tiếp xúc kém | TP3 (VA) chạm ray nguồn, dòng đo trên Rref tụt | Phủ gel lên miếng niken, làm ẩm ngón tay; giảm dòng xuống ~100 µA ở 5 kHz; firmware kiểm tra biên độ dòng trên Rref và báo "đặt lại ngón tay" |

## Cần chốt ngay

- [ ] Tên người phụ trách B và C.
- [ ] 30/11 là ngày nộp báo cáo hay ngày bảo vệ có demo.
- [x] Đã đặt PCB (100 nghìn / 10 tấm). Còn theo dõi ngày nhận hàng so với mốc 22/11.
- [x] Phân chân STM32: đã chốt theo schematic (bảng ở mục Kiến trúc).
- [ ] Đối chiếu sơ đồ chân AD8226 với datasheet trước khi hàn.
- [ ] Cách cấp nguồn cho Pi (sụt áp qua D1) và chọn F1, FB1 theo dòng thật của Pi.
- [ ] Máy tham chiếu để so sánh: InBody ở đâu, ai liên hệ.
- [x] Máy in 3D: tự in, nhựa có sẵn.
