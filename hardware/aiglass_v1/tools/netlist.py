# AiGlass v1 — single source of truth for schematic + PCB (WS1)
# Each part: ref, value, footprint "Lib:Name", MPN, LCSC, {pad: net}, group, dnp
FP_R="Resistor_SMD:R_0402_1005Metric"; FP_C="Capacitor_SMD:C_0402_1005Metric"; FP_C6="Capacitor_SMD:C_0603_1608Metric"
parts=[]
def P(ref,val,fp,mpn,lcsc,pads,board="main",dnp=False,desc=""):
    parts.append(dict(ref=ref,val=val,fp=fp,mpn=mpn,lcsc=lcsc,pads=pads,board=board,dnp=dnp,desc=desc))
def R(ref,val,a,b,lcsc="",board="main",dnp=False): P(ref,val,FP_R,f"0402 {val} 1%",lcsc,{"1":a,"2":b},board,dnp)
def C(ref,val,a,b,lcsc="",fp=None,board="main",dnp=False): P(ref,val,fp or FP_C,f"{'0603' if fp==FP_C6 else '0402'} {val}",lcsc,{"1":a,"2":b},board,dnp)

# ---------- ESP32-S3R8 ----------
esp={ "1":"RF_LNA","2":"3V3","3":"3V3","4":"CHIP_PU","5":"GPIO0_LED","6":"TOUCH1","7":"TOUCH2","8":"TOUCH3",
 "9":"I2S_BCLK","10":"I2S_LRCLK","11":"I2S_DOUT","12":"OLED_SCLK","13":"OLED_DC","14":"OLED_MOSI",
 "15":"CAM_XCLK","16":"CAM_D6","17":"CAM_D5","18":"CAM_PCLK","19":"CAM_D4","20":"3V3",
 "21":"CAM_D0","22":"CAM_D3","23":"CAM_D1","24":"CAM_D2","25":"USB_DN","26":"USB_DP","27":"OLED_RST",
 "29":"VDD_SPI","30":"FL_IO3","31":"FL_IO2","32":"FL_CS","33":"FL_CLK","34":"FL_DO","35":"FL_DI",
 "36":"CAM_D7","37":"CAM_HREF","43":"CAM_VSYNC","44":"I2C_SCL","45":"I2C_SDA","46":"3V3",
 "47":"MIC_DATA","48":"MIC_CLK","49":"OLED_CS_L","50":"OLED_CS_R","51":"GPIO45","52":"CAM_PWDN",
 "53":"XTAL_N","54":"XTAL_P","55":"3V3","56":"3V3","57":"GND"}
P("U1","ESP32-S3R8","Package_DFN_QFN:QFN-56-1EP_7x7mm_P0.4mm_EP4x4mm","ESP32-S3R8","C2913194",esp,desc="SoC, 8MB PSRAM")
P("U2","W25Q128JVSIQ","Package_SO:SOIC-8_5.23x5.23mm_P1.27mm","W25Q128JVSIQ","C97521",
  {"1":"FL_CS","2":"FL_DO","3":"FL_IO2","4":"GND","5":"FL_DI","6":"FL_CLK","7":"FL_IO3","8":"VDD_SPI"},desc="16MB QSPI flash")
P("Y1","40MHz 10pF","Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm","S3240000101040","C426988",{"1":"XTAL_P","2":"GND","3":"XTAL_N","4":"GND"})
C("C1","12pF","XTAL_P","GND","C1547"); C("C2","12pF","XTAL_N","GND","C1547")
R("R1","10k","3V3","CHIP_PU","C25744"); C("C3","1uF","CHIP_PU","GND","C52923")
C("C4","10uF","3V3","GND","C19702",FP_C6); C("C5","100nF","3V3","GND","C1525")   # VDDA
C("C6","100nF","3V3","GND","C1525"); C("C7","100nF","3V3","GND","C1525")          # VDD3P3, RTC
C("C8","1uF","VDD_SPI","GND","C52923"); C("C9","100nF","3V3","GND","C1525")       # VDD_SPI, CPU
R("R2","10k","GPIO45","GND","C25744")      # strap: VDD_SPI = 3.3 V
R("R3","10k","CAM_PWDN","GND","C25744")    # strap-safe, camera on at boot
R("R4","4.7k","I2C_SDA","3V3","C25900"); R("R5","4.7k","I2C_SCL","3V3","C25900")
R("R6","1k","3V3","LED_A","C11702")        # capture LED (off-board), cathode -> GPIO0
# RF pi-match (tune with VNA): shunt-series-shunt + antenna
C("C10","DNP","RF_LNA","GND","",dnp=True); R("R7","0R","RF_LNA","RF_ANT","C17168"); C("C11","DNP","RF_ANT","GND","",dnp=True)
P("AE1","2450AT18A100","RF_Antenna:Johanson_2450AT18x100","2450AT18A100E","C89334",{"1":"RF_ANT","2":""},desc="2.4GHz chip antenna")

# ---------- USB-C + charger ----------
usb={"A1":"GND","B12":"GND","B1":"GND","A12":"GND","A4":"VBUS","B9":"VBUS","B4":"VBUS","A9":"VBUS",
     "A5":"CC1","B5":"CC2","A6":"USBC_DP","B6":"USBC_DP","A7":"USBC_DN","B7":"USBC_DN","A8":"","B8":"","S1":"GND"}
P("J1","USB-C 16P","Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12","TYPE-C-31-M-12","C165948",usb)
R("R8","5.1k","CC1","GND","C25905"); R("R9","5.1k","CC2","GND","C25905")
P("U3","USBLC6-2SC6","Package_TO_SOT_SMD:SOT-23-6","USBLC6-2SC6","C7519",
  {"1":"USBC_DN","2":"GND","3":"USBC_DP","4":"USB_DP","5":"VBUS","6":"USB_DN"},desc="USB ESD")
P("U4","BQ25186","aiglass:WSON-10-1EP_2.2x2mm_P0.4mm_TI_DLH","BQ25186DLHR","C44639442",
  {"10":"VBUS","1":"VSYS","2":"VBAT","5":"GND","8":"I2C_SCL","7":"I2C_SDA","9":"CHG_INT","6":"TS_MR","4":"GND","3":"","11":"GND"},desc="I2C charger, power path, ship mode")
C("C12","1uF 25V","VBUS","GND","C15849",FP_C6); C("C13","10uF","VSYS","GND","C19702",FP_C6); C("C14","1uF","VBAT","GND","C52923")
R("R10","10k","TS_MR","GND","C25744")      # TS unused (no NTC); button pulls TS/MR to GND
P("U5","MAX17048G+T10","Package_DFN_QFN:TDFN-8-1EP_2x2mm_P0.5mm_EP0.8x1.2mm","MAX17048G+T10","C2682616",
  {"1":"GND","2":"VBAT","3":"VBAT","4":"GND","5":"","6":"GND","7":"I2C_SCL","8":"I2C_SDA","9":"GND"},desc="fuel gauge")
C("C15","100nF","VBAT","GND","C1525")
P("U6","TPS63001DRCR","Package_SON:Texas_DRC0010J","TPS63001DRCR","C28060",
  {"1":"3V3","2":"SW2","3":"GND","4":"SW1","5":"VSYS","6":"VSYS","7":"GND","8":"VSYS","9":"GND","10":"3V3","11":"GND"},desc="3.3V buck-boost")
P("L1","1.5uH","Inductor_SMD:L_1008_2520Metric","FHD252012S1R5MT","C602013",{"1":"SW1","2":"SW2"})
C("C16","10uF","VSYS","GND","C19702",FP_C6); C("C17","22uF","3V3","GND","C59461",FP_C6); C("C18","22uF","3V3","GND","C59461",FP_C6)

# ---------- camera power + connector (AI-Thinker 24-pin pinout, verify module) ----------
P("U7","XC6206P282MR","Package_TO_SOT_SMD:SOT-23","XC6206P282MR","C347374",{"1":"GND","2":"CAM_AVDD","3":"3V3"},desc="2.8V AVDD")
P("U8","XC6206P152MR","Package_TO_SOT_SMD:SOT-23","XC6206P152MR","C56110",{"1":"GND","2":"CAM_DVDD","3":"3V3"},desc="1.5V DVDD")
C("C19","1uF","CAM_AVDD","GND","C52923"); C("C20","1uF","CAM_DVDD","GND","C52923"); C("C21","1uF","3V3","GND","C52923")
R("R11","10k","CAM_RST","3V3","C25744"); C("C22","100nF","CAM_RST","GND","C1525")
cam={"1":"","2":"GND","3":"I2C_SDA","4":"CAM_AVDD","5":"I2C_SCL","6":"CAM_RST","7":"CAM_VSYNC","8":"CAM_PWDN",
     "9":"CAM_HREF","10":"CAM_DVDD","11":"3V3","12":"CAM_D7","13":"CAM_XCLK","14":"CAM_D6","15":"GND","16":"CAM_D5",
     "17":"CAM_PCLK","18":"CAM_D4","19":"CAM_D0","20":"CAM_D3","21":"CAM_D1","22":"CAM_D2","23":"","24":"","MP":"GND"}
P("J2","FH12-24S-0.5SH","Connector_FFC-FPC:Hirose_FH12-24S-0.5SH_1x24-1MP_P0.50mm_Horizontal","FH12-24S-0.5SH(55)","C202112",cam,desc="OV5640 DVP FPC")

# ---------- audio, IMU ----------
P("U9","MAX98357AETE+T","Package_DFN_QFN:TQFN-16-1EP_3x3mm_P0.5mm_EP1.23x1.23mm","MAX98357AETE+T","C910544",
  {"1":"I2S_DOUT","2":"","3":"GND","4":"AMP_SD","5":"","6":"","7":"VSYS","8":"VSYS","9":"SPK_P","10":"SPK_N","11":"GND","12":"","13":"","14":"I2S_LRCLK","15":"GND","16":"I2S_BCLK","17":"GND"},desc="I2S class-D amp")
R("R12","680k","AMP_SD","3V3","C4131"); C("C23","10uF","VSYS","GND","C19702",FP_C6); C("C24","100nF","VSYS","GND","C1525")
P("U10","LIS2DH12TR","Package_LGA:LGA-12_2x2mm_P0.5mm","LIS2DH12TR","C110926",
  {"1":"I2C_SCL","2":"3V3","3":"GND","4":"I2C_SDA","5":"GND","6":"GND","7":"GND","8":"GND","9":"3V3","10":"3V3","11":"","12":""},desc="accelerometer 0x18")
C("C25","100nF","3V3","GND","C1525")
P("MK1","SPH0641LM4H-1","Sensor_Audio:Knowles_LGA-5_3.5x2.65mm","SPH0641LM4H-1","C497724",
  {"1":"MIC_DATA","2":"GND","3":"GND","4":"MIC_CLK","5":"3V3"},desc="PDM mic, bottom port")
C("C26","100nF","3V3","GND","C1525")

# ---------- wire pads / touch / test ----------
PAD="aiglass:WirePad_0.7x1.4"; PADL="aiglass:WirePad_1.2x2.0"
hinge=["VBAT","GND","3V3","GND","OLED_SCLK","OLED_MOSI","OLED_DC","OLED_RST","OLED_CS_L","OLED_CS_R"]
for i,n in enumerate(hinge): P(f"H{i+1}",n,PAD,"","",{"1":n},desc="hinge wire pad")
P("BT1","BAT1+",PADL,"","",{"1":"VBAT"}); P("BT2","BAT1-",PADL,"","",{"1":"GND"})
P("SP1","SPK+",PAD,"","",{"1":"SPK_P"}); P("SP2","SPK-",PAD,"","",{"1":"SPK_N"})
P("SW1","PWR",PAD,"","",{"1":"TS_MR"}); P("SW2","PWR_GND",PAD,"","",{"1":"GND"})
P("LD1","LED_A",PAD,"","",{"1":"LED_A"}); P("LD2","LED_K",PAD,"","",{"1":"GPIO0_LED"})
for i,(n) in enumerate(["TOUCH1","TOUCH2","TOUCH3"]): P(f"TP{i+1}",n,"aiglass:TouchPad_9x7_Back","","",{"1":n},desc="cap touch pad (bottom copper)")
for ref,n in [("TP4","GPIO0_LED"),("TP5","CHIP_PU"),("TP6","3V3"),("TP7","GND"),("TP8","VSYS"),("TP9","CHG_INT")]:
    P(ref,n,"aiglass:TestPad_0.8","","",{"1":n},desc="test pad")

# ---------- OLED adapter (x2 on panel: board "oledA","oledB") ----------
oled_pins={"1":"GND","2":"C2P","3":"C2N","4":"C1P","5":"C1N","6":"O3V3","7":"","8":"GND","9":"O3V3","10":"GND","11":"GND","12":"GND",
 "13":"O_CS","14":"O_RST","15":"O_DC","16":"GND","17":"GND","18":"O_SCLK","19":"O_MOSI","20":"","21":"GND","22":"GND","23":"GND","24":"GND","25":"GND",
 "26":"IREF","27":"VCOMH","28":"VCC","29":"GND","30":"GND","MP":"GND"}
for b,s in (("oledA","A"),("oledB","B")):
    pre=f"{s}_"
    pm={k:(pre+v if v and v!="GND" else v) for k,v in oled_pins.items()}
    P(f"J{s}1","FH12-30S-0.5SH","Connector_FFC-FPC:Hirose_FH12-30S-0.5SH_1x30-1MP_P0.50mm_Horizontal","FH12-30S-0.5SH(55)","C506793",pm,board=b,desc="SSD1306 panel FPC")
    C(f"C{s}1","1uF",pre+"C1P",pre+"C1N","C52923",board=b); C(f"C{s}2","1uF",pre+"C2P",pre+"C2N","C52923",board=b)
    C(f"C{s}3","4.7uF 16V",pre+"VCC","GND","C19666",FP_C6,board=b); C(f"C{s}4","4.7uF 16V",pre+"VCOMH","GND","C19666",FP_C6,board=b)
    C(f"C{s}5","1uF",pre+"O3V3","GND","C52923",board=b); R(f"R{s}1","390k",pre+"IREF","GND","C25782",board=b)
    for i,n in enumerate(["O3V3","GND","O_SCLK","O_MOSI","O_DC","O_RST","O_CS"]):
        P(f"W{s}{i+1}",n,PAD,"","",{"1":(pre+n if n!="GND" else n)},board=b,desc="wire pad to hinge")
