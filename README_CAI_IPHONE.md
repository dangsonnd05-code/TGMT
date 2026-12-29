# Hướng dẫn tạo file `.ipa` cho iPhone bằng GitHub Actions (từ máy Windows)

Vì Windows không có Xcode/macOS nên không thể biên dịch trực tiếp file `.ipa` trên máy cá nhân. Toàn bộ mã nguồn iOS (`SwiftUI + Objective-C++ + C++17 OpenCV 4.10.0`) và cấu hình build tự động đã được chuẩn bị sẵn trong thư mục `PanoramaStudio-iOS`.

## Bước 1: Đưa thư mục `PanoramaStudio-iOS` lên GitHub của bạn
1. Đăng nhập GitHub và tạo 1 repository mới (ví dụ `PanoramaStudio-iOS`).
2. Mở Terminal (PowerShell) tại `d:\TGMT\PanoramaStudio-iOS` và chạy:
   ```powershell
   git init
   git add .
   git commit -m "Initial PanoramaStudio iOS port"
   git branch -M main
   git remote add origin https://github.com/<ten-tai-khoan-cua-ban>/PanoramaStudio-iOS.git
   git push -u origin main
   ```

## Bước 2: Tải file `.ipa` từ GitHub Actions (tự động build trên macOS)
1. Vào tab **Actions** trên repo GitHub vừa đẩy lên, chờ workflow **Build Unsigned iOS IPA** chạy xong (~3–5 phút).
2. Mở lần chạy thành công, kéo xuống mục **Artifacts**, bấm tải **`PanoramaStudio-unsigned`** về máy Windows và giải nén để lấy file `PanoramaStudio-unsigned.ipa`.

## Bước 3: Cài file `.ipa` vào iPhone trên Windows bằng Sideloadly
1. Tải và cài **Sideloadly** (https://sideloadly.io/) + **iTunes** bản web Apple (không dùng bản Microsoft Store) trên Windows.
2. Cắm iPhone vào máy tính bằng cáp USB và bấm **Tin cậy (Trust)** trên màn hình iPhone.
3. Mở Sideloadly, kéo file `PanoramaStudio-unsigned.ipa` vào, nhập email **Apple ID** của bạn (tài khoản Apple miễn phí dùng bình thường), bấm **Start**.
4. Trên iPhone, vào **Cài đặt → Cài đặt chung → Quản lý VPN & Thiết bị** → chọn email Apple ID của bạn → bấm **Tin cậy (Trust)** để mở ứng dụng.
