/*
  Smart.ino - Cập nhật: bỏ hiển thị soil trên OLED để không che P/F
  - Đã xóa phần hiển thị soil (%) trên OLED.
  - Đã điều chỉnh vị trí hiển thị hàng cuối để đảm bảo P/F hiển thị rõ ràng.
*/

// Thông tin template và token Blynk
#define BLYNK_TEMPLATE_ID "TMPL6iRgL-J9e" // ID template Blynk dùng cho dự án
#define BLYNK_TEMPLATE_NAME "Smart"      // Tên template Blynk
#define BLYNK_AUTH_TOKEN "UFjJXyHdDlZttAc3hctfeBqDoBjEpy5l" // Token xác thực Blynk

#include <WiFi.h>               // Thư viện WiFi cho ESP32
#include <BlynkSimpleEsp32.h>   // Thư viện Blynk cho ESP32
#include "DHT.h"                // Thư viện đọc cảm biến DHT
#include <U8g2lib.h>            // Thư viện điều khiển OLED (U8g2)

// ==== Chân kết nối ====
// Định nghĩa chân kết nối theo board
#define DHTPIN 26         // Chân dữ liệu DHT11
#define DHTTYPE DHT11     // Loại cảm biến DHT là DHT11
#define RELAY1_PIN 25     // Chân điều khiển Relay 1 (P)
#define RELAY2_PIN 33     // Chân điều khiển Relay 2 (F)
#define SOIL_PIN 39       // Chân đọc cảm biến độ ẩm đất (ADC)
#define DUST_PIN 36       // Chân đọc cảm biến bụi (ADC)
#define BUZZER_PIN 2      // Chân điều khiển còi/buzzer
#define mode 34           // Chân nút chuyển chế độ AUTO/MANUAL
#define test1 35          // Chân nút test cho relay1 (manual)
#define test2 32          // Chân nút test cho relay2 (manual)

// ==== OLED ====
// Khởi tạo đối tượng u8g2 cho màn SH1106 128x64, giao tiếp I2C phần cứng
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE); // u8g2 object

// ==== WiFi ====
// Thông tin WiFi để kết nối
char ssid[] = "IoTVision_2.4GHz";         // Tên mạng WiFi
char pass[] = "iotvision@2022";       // Mật khẩu WiFi

// ==== Biến toàn cục ====
// Khai báo đối tượng và biến dùng chung
DHT dht(DHTPIN, DHTTYPE);     // Khởi tạo DHT với chân và loại
BlynkTimer timer;             // Timer của Blynk để gọi hàm định kỳ
WidgetLED ledRelay1(V5);      // LED ảo trên app Blynk cho relay1 (virtual pin V5)
WidgetLED ledRelay2(V6);      // LED ảo trên app Blynk cho relay2 (virtual pin V6)

float nguongCao = 70;         // Ngưỡng nhiệt độ cao (đơn vị C) mặc định
float nguongThap = 40;        // Ngưỡng độ ẩm thấp (đơn vị %) mặc định
float doAmThucTe = 0;         // Biến lưu độ ẩm không khí thực tế
float nhietDo = 0;            // Biến lưu nhiệt độ thực tế
float doBui = 0;              // Biến lưu giá trị bụi
int soilRaw = 0;              // Giá trị ADC thô của cảm biến đất
float soilPercent = 0.0;      // Độ ẩm đất tính theo phần trăm

bool relay1State = LOW;       // Trạng thái hiện tại của relay1 (false = tắt)
bool relay2State = LOW;       // Trạng thái hiện tại của relay2 (false = tắt)

bool autoMode = true;         // true = AUTO, false = MANUAL (mặc định AUTO) // ban đầu lên màn hình là auto 
bool lastModeButtonState = HIGH; // Lưu trạng thái trước của nút mode (dùng cho debounce) // lưu trạng thái FAN VÀ PUMP CỦA TRẠNG THÁI MODE TRƯỚC 
unsigned long lastDebounceTime = 0; // Thời điểm thay đổi cuối (debounce) 
const unsigned long debounceDelay = 200; // Thời gian debounce (ms) // 

// ==== Nhận ngưỡng từ Blynk ====
// Khi người dùng thay đổi slider trên Blynk

BLYNK_WRITE(V2) { nguongCao = param.asFloat(); } // Nhận ngưỡng thấp từ virtual pin V2

// ==== Hàm đọc cảm biến bụi ====
// Hàm trả về giá trị bụi ước lượng (đơn vị tuỳ cách tính)
float readDust() {
  int raw = analogRead(DUST_PIN);                          // Đọc ADC từ chân DUST_PIN
  float voltage = raw * (3.3 / 4095.0);                    // Chuyển ADC (0..4095) -> điện áp (V) cho ESP32
  float dustDensity = (voltage - 0.9) * 1000.0;            // Quy đổi theo công thức cảm biến (ví dụ)
  if (dustDensity < 0) dustDensity = 0;                    // Nếu < 0 thì gán 0 (không âm) // nếu độ bụi <0 thì gán =0 
  return dustDensity;                                      // Trả về mật độ bụi
}

// ==== Hiển thị OLED ====
// Hàm vẽ lên màn OLED các thông số và trạng thái relay
void showOLED() {
  u8g2.clearBuffer();                                      // Xoá bộ đệm vẽ (chuẩn bị vẽ mới)
  u8g2.setFont(u8g2_font_ncenB08_tr);                      // Chọn font chữ cho OLED
  u8g2.setCursor(0, 15);                                   // Đặt con trỏ vẽ (x=0, y=15)
  u8g2.print("Nhiet do: "); u8g2.print(nhietDo); u8g2.print(" C"); // In nhiệt độ + đơn vị

  u8g2.setCursor(0, 30);                                   // Chuyển con trỏ tới hàng tiếp theo
  u8g2.print("Do am: "); u8g2.print(doAmThucTe); u8g2.print(" %"); // In độ ẩm không khí

  u8g2.setCursor(0, 45);                                   // Dòng tiếp theo
  u8g2.print("Bui: "); u8g2.print(doBui); u8g2.print(" ug/m3");   // In giá trị bụi

  // Xóa hiển thị Soil trên OLED để không che P/F.
  // Đặt hàng cuối cao hơn một chút để hiển thị Mode + P/F rõ ràng
  u8g2.setCursor(0, 58);                                   // Dòng cuối (gần đáy)
  u8g2.print(autoMode ? "Mode:AUTO " : "Mode:MANUAL ");    // In chế độ hiện tại
  u8g2.print("P:"); u8g2.print(relay1State ? "ON " : "OFF "); // In trạng thái Relay P (relay1)
  u8g2.print("F:"); u8g2.print(relay2State ? "ON" : "OFF");   // In trạng thái Relay F (relay2)

  u8g2.sendBuffer();                                       // Gửi bộ đệm tới màn hình để hiện thị
}

// ==== Đọc cảm biến + điều khiển AUTO ====
// Hàm đọc DHT, đất, bụi và tự động điều khiển relay nếu ở AUTO
void readSensors() {
  float h = dht.readHumidity();                             // Đọc độ ẩm từ DHT11
  float t = dht.readTemperature();                          // Đọc nhiệt độ từ DHT11

  if (isnan(h) || isnan(t)) {                               // Kiểm tra lỗi đọc
    Serial.println("❌ Lỗi đọc DHT11!");                    // In thông báo lỗi
    return;                                                 // Dừng hàm nếu lỗi
  }

  doAmThucTe = h;                                           // Lưu độ ẩm vào biến toàn cục
  nhietDo = t;                                              // Lưu nhiệt độ vào biến toàn cục
  doBui = readDust();                                       // Gọi hàm đọc bụi và lưu kết quả
  soilRaw = analogRead(SOIL_PIN);                           // Đọc ADC cảm biến đất (thô)

  // Chuyển giá trị analog của cảm biến đất sang phần trăm (0..100%)
  // Giả định: raw = 0 => hoàn toàn ướt (100%), raw = 4095 => hoàn toàn khô (0%)
  soilPercent = (1.0 - (float)soilRaw / 4095.0) * 100.0;    // Quy đổi ADC -> %
  if (soilPercent < 0) soilPercent = 0;                     // Giới hạn dưới
  if (soilPercent > 100) soilPercent = 100;                 // Giới hạn trên

  // Gửi dữ liệu lên Blynk (V3: độ ẩm không khí, V4: nhiệt độ, V7: bụi, V9: độ ẩm đất %)
  Blynk.virtualWrite(V3, doAmThucTe);                       // Gửi độ ẩm lên V3
  Blynk.virtualWrite(V4, nhietDo);                          // Gửi nhiệt độ lên V4
  Blynk.virtualWrite(V7, doBui);                            // Gửi bụi lên V7
  Blynk.virtualWrite(V9, soilPercent);                      // Gửi soil% lên V9 (không hiển thị trên OLED)

  // Nếu đang ở AUTO MODE thì điều khiển theo cảm biến
  if (autoMode) {
    if (nhietDo > nguongCao) {                              // Nếu nhiệt độ vượt ngưỡng cao
      relay1State = HIGH;                                   // Bật relay1
    } else {
      relay1State = LOW;                                    // Ngược lại tắt relay1
    }
    if (doAmThucTe < nguongThap) {                          // Nếu độ ẩm không khí thấp hơn ngưỡng
      relay2State = HIGH;                                   // Bật relay2
    } else {
      relay2State = LOW;                                    // Ngược lại tắt relay2
    }
  }

  digitalWrite(RELAY1_PIN, relay1State);                    // Ghi trạng thái relay1 ra chân vật lý
  digitalWrite(RELAY2_PIN, relay2State);                    // Ghi trạng thái relay2 ra chân vật lý

  if (relay1State) ledRelay1.on(); else ledRelay1.off();    // Cập nhật LED ảo relay1 trên Blynk
  if (relay2State) ledRelay2.on(); else ledRelay2.off();    // Cập nhật LED ảo relay2 trên Blynk

  showOLED();                                               // Cập nhật màn hình OLED với dữ liệu mới

  Serial.print("Nhiet do: "); Serial.print(nhietDo);        // In nhiệt độ ra Serial
  Serial.print(" | Do am: "); Serial.print(doAmThucTe);     // In độ ẩm ra Serial
  Serial.print(" | Bui: "); Serial.print(doBui);            // In bụi ra Serial
  Serial.print(" | Do am dat raw: "); Serial.print(soilRaw);// In ADC đất thô ra Serial
  Serial.print(" | Do am dat %: "); Serial.println(soilPercent); // In soil% ra Serial và xuống dòng
}

// ==== Kiểm tra kết nối ====
// Hàm kiểm tra và auto reconnect WiFi / Blynk
void checkConnection() {
  if (WiFi.status() != WL_CONNECTED) {                      // Nếu WiFi không kết nối
    Serial.println("⚠️ Mất WiFi, thử kết nối lại...");      // In cảnh báo
    WiFi.begin(ssid, pass);                                 // Thử kết nối lại WiFi
  }
  if (!Blynk.connected()) {                                 // Nếu Blynk không connected
    Serial.println("⚠️ Mất kết nối Blynk, reconnect...");   // In cảnh báo
    Blynk.connect();                                        // Thử kết nối lại Blynk
  }
}

// ==== Đọc nút mode để đổi chế độ ====
// Hàm kiểm tra nút mode (AUTO/MANUAL) có debounce
void checkModeButton() {
  bool currentState = digitalRead(mode);      //Đọc trạng thái chân số có tên (biến) mode. digitalRead() trả về HIGH hoặc LOW (int), lưu vào currentState (kiểu bool vẫn hoạt động nhưng thường thấy int).              // Đọc trạng thái hiện tại của nút mode

  // Kiểm tra cạnh nhấn (HIGH -> LOW) và debounce
  if (currentState == LOW && lastModeButtonState == HIGH && (millis() - lastDebounceTime) > debounceDelay) //lastModeButtonState == HIGH: trạng thái trước đó là "không nhấn" — khi kết hợp với currentState==LOW ;//(millis() - lastDebounceTime) > debounceDelay: kiểm tra khoảng thời gian kể từ lần thay đổi chấp nhận được trước đó. //lastDebounceTime là thời điểm (millis()) khi ta chấp nhận/ghi nhận lần nhấn trước //
  {
    autoMode = !autoMode;                                   // Đảo chế độ AUTO <-> MANUAL
    Serial.println(autoMode ? "➡️ AUTO MODE" : "➡️ MANUAL MODE"); // In trạng thái mới
    lastDebounceTime = millis();                            // Cập nhật thời điểm debounce

    // Cập nhật OLED ngay khi đổi chế độ để phản hồi tức thì
    showOLED();
  }

  lastModeButtonState = currentState;                       // Lưu trạng thái hiện tại cho lần kiểm tra tiếp
}

// ==== Đọc nút test1/test2 khi ở MANUAL ====
// Hàm điều khiển thủ công: khi ở MANUAL, relay theo trạng thái nút test1/test2
void manualControl() {
  if (!autoMode) {                                          // Chỉ hoạt động khi ở chế độ MANUAL
    // Khi ở MANUAL: trạng thái relay phụ thuộc trực tiếp vào trạng thái nút nhấn
    bool r1 = (digitalRead(test1) == LOW);                  // Nếu nút test1 nhấn (active LOW) -> true
    bool r2 = (digitalRead(test2) == LOW);                  // Nếu nút test2 nhấn (active LOW) -> true

    relay1State = r1;                                       // Gán trạng thái relay1 theo nút
    relay2State = r2;                                       // Gán trạng thái relay2 theo nút

    digitalWrite(RELAY1_PIN, relay1State);                  // Viết trạng thái relay1 ra chân vật lý
    digitalWrite(RELAY2_PIN, relay2State);                  // Viết trạng thái relay2 ra chân vật lý

    // Cập nhật Widget LED trên Blynk ngay
    if (relay1State) ledRelay1.on(); else ledRelay1.off();  // Bật/tắt LED ảo relay1
    if (relay2State) ledRelay2.on(); else ledRelay2.off();  // Bật/tắt LED ảo relay2

    // Hiển thị OLED tức thì để khi nhấn/nhả thấy ON/OFF trên màn hình
    showOLED();
  }
}

void setup() {
  Serial.begin(115200);                                     // Khởi động Serial với tốc độ 115200
  dht.begin();                                              // Khởi tạo cảm biến DHT
  u8g2.begin();                                             // Khởi tạo màn OLED

  pinMode(RELAY1_PIN, OUTPUT);                              // Đặt chân relay1 là OUTPUT
  pinMode(RELAY2_PIN, OUTPUT);                              // Đặt chân relay2 là OUTPUT
  pinMode(BUZZER_PIN, OUTPUT);                              // Đặt chân buzzer là OUTPUT
  pinMode(mode, INPUT_PULLUP);                              // Đặt chân nút mode là INPUT với PULLUP
  pinMode(test1, INPUT_PULLUP);                             // Đặt chân test1 là INPUT_PULLUP
  pinMode(test2, INPUT_PULLUP);                             // Đặt chân test2 là INPUT_PULLUP

  digitalWrite(RELAY1_PIN, LOW);                            // Khởi tạo relay1 ở trạng thái LOW (tắt)
  digitalWrite(RELAY2_PIN, LOW);                            // Khởi tạo relay2 ở trạng thái LOW (tắt)
  digitalWrite(BUZZER_PIN, LOW);                           // Tắt còi mặc định (nếu active LOW thì HIGH = tắt)

  WiFi.begin(ssid, pass);                                   // Bắt đầu kết nối WiFi với ssid và pass
  Blynk.config(BLYNK_AUTH_TOKEN);                           // Cấu hình Blynk với token
  Blynk.connect();                                          // Kết nối tới server Blynk

  timer.setInterval(2000L, readSensors);                    // Thiết lập gọi readSensors() mỗi 2000 ms
  timer.setInterval(10000L, checkConnection);               // Thiết lập gọi checkConnection() mỗi 10000 ms

  Serial.println("✅ He thong khoi dong hoan tat!");         // In thông báo khởi động xong
}

void loop() {
  if (Blynk.connected()) Blynk.run();                       // Nếu Blynk kết nối, chạy Blynk.run()
  timer.run();                                              // Chạy timer (để gọi hàm định kỳ)

  checkModeButton(); // kiểm tra nút chuyển chế độ               // Kiểm tra nút mode (debounce)
  manualControl();   // nếu đang ở MANUAL thì đọc test1/test2 và cập nhật OLED ngay // Thực hiện điều khiển manual nếu cần

  // Còi báo đất khô -> dùng soilPercent (ví dụ: báo khi < 15%)
  if (soilPercent < 15.0)                                   // Nếu soil% < 15 -> cảnh báo khô
    digitalWrite(BUZZER_PIN, High);                          // Bật còi (nếu dùng active LOW)
  else
    digitalWrite(BUZZER_PIN, LOW);                         // Tắt còi (nếu dùng active LOW)
}