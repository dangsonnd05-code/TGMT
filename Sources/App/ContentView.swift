import SwiftUI
import PhotosUI
import UniformTypeIdentifiers
import UIKit

struct SelectedPhotoItem: Identifiable {
    let id = UUID()
    let image: UIImage
}

struct ActivityView: UIViewControllerRepresentable {
    let activityItems: [Any]
    func makeUIViewController(context: Context) -> UIActivityViewController {
        UIActivityViewController(activityItems: activityItems, applicationActivities: nil)
    }
    func updateUIViewController(_ uiViewController: UIActivityViewController, context: Context) {}
}

struct ContentView: View {
    @State private var inputPhotos: [SelectedPhotoItem] = []
    @State private var pickerItems: [PhotosPickerItem] = []
    @State private var showPhotosPicker = false
    @State private var showFolderPicker = false

    @State private var autoCrop = true
    @State private var waveCorrection = true
    @State private var isProcessing = false
    @State private var loadingMessage = "Đang tự động ghép Panorama..."

    @State private var rawResult: UIImage?
    @State private var croppedResult: UIImage?
    @State private var displayImage: UIImage?
    @State private var showingCropped = true
    @State private var lastDurationMs = 0

    @State private var zoomScale: CGFloat = 1.0
    @State private var lastZoom: CGFloat = 1.0
    @State private var panOffset: CGSize = .zero
    @State private var lastPan: CGSize = .zero

    @State private var showCropSheet = false
    @State private var cropLeft: Double = 0.0
    @State private var cropTop: Double = 0.0
    @State private var cropRight: Double = 1.0
    @State private var cropBottom: Double = 1.0

    @State private var showPostProcessSheet = false
    @State private var brightness: Double = 0.0
    @State private var contrast: Double = 1.0
    @State private var sharpness: Double = 0.0

    @State private var shareImageItem: UIImage?
    @State private var alertMessage: String?

    var body: some View {
        VStack(spacing: 8) {
            // Header
            HStack(spacing: 6) {
                Text("Panorama Studio")
                    .font(.system(size: 17, weight: .bold))
                    .foregroundColor(.white)
                    .lineLimit(1)
                Spacer()
                Button("Ảnh mẫu") { loadSampleImages() }
                    .buttonStyle(.borderedProminent)
                    .tint(.indigo)
                    .font(.caption)
                Button("Thư mục") { showFolderPicker = true }
                    .buttonStyle(.borderedProminent)
                    .tint(.purple)
                    .font(.caption)
                Button("Chọn ảnh") { showPhotosPicker = true }
                    .buttonStyle(.borderedProminent)
                    .tint(.deepPurple)
                    .font(.caption)
            }
            .padding(.horizontal, 8)
            .padding(.top, 4)

            // Main Viewport
            ZStack {
                Color.black
                if let img = displayImage {
                    Image(uiImage: img)
                        .resizable()
                        .scaledToFit()
                        .scaleEffect(zoomScale)
                        .offset(panOffset)
                        .gesture(
                            MagnificationGesture()
                                .onChanged { val in zoomScale = max(1.0, min(6.0, lastZoom * val)) }
                                .onEnded { _ in lastZoom = zoomScale }
                        )
                        .simultaneousGesture(
                            DragGesture()
                                .onChanged { val in
                                    panOffset = CGSize(width: lastPan.width + val.translation.width,
                                                       height: lastPan.height + val.translation.height)
                                }
                                .onEnded { _ in lastPan = panOffset }
                        )
                        .onTapGesture(count: 2) {
                            withAnimation {
                                zoomScale = 1.0; lastZoom = 1.0
                                panOffset = .zero; lastPan = .zero
                            }
                        }
                } else {
                    Text("Chọn từ 2 ảnh trở lên để ghép\nChạm đúp để phóng to/thu nhỏ")
                        .font(.subheadline)
                        .foregroundColor(.gray)
                        .multilineTextAlignment(.center)
                }

                if let img = displayImage {
                    VStack(alignment: .leading, spacing: 6) {
                        HStack {
                            VStack(alignment: .leading, spacing: 4) {
                                let w = Int(img.size.width * img.scale)
                                let h = Int(img.size.height * img.scale)
                                Text("\(w)x\(h) px | \(lastDurationMs)ms | Tự động (\(showingCropped ? "Đã cắt" : "Khung gốc"))")
                                    .font(.system(size: 11, weight: .bold))
                                    .foregroundColor(.green)
                                Button(showingCropped ? "Xem khung gốc" : "Xem bản đã cắt") {
                                    showingCropped.toggle()
                                    displayImage = showingCropped ? (croppedResult ?? rawResult) : rawResult
                                    resetZoom()
                                }
                                .buttonStyle(.borderedProminent)
                                .tint(.purple)
                                .font(.system(size: 11))
                            }
                            .padding(6)
                            .background(Color.black.opacity(0.65))
                            .cornerRadius(8)
                            Spacer()
                        }
                        Spacer()
                    }
                    .padding(8)
                }

                if isProcessing {
                    VStack(spacing: 10) {
                        ProgressView().tint(.white)
                        Text(loadingMessage)
                            .font(.subheadline)
                            .foregroundColor(.white)
                    }
                    .padding(18)
                    .background(Color.black.opacity(0.8))
                    .cornerRadius(12)
                }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .clipped()

            // Thumbnail strip
            HStack(spacing: 8) {
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 8) {
                        ForEach(Array(inputPhotos.enumerated()), id: \.element.id) { idx, item in
                            ZStack(alignment: .topTrailing) {
                                Image(uiImage: item.image)
                                    .resizable()
                                    .scaledToFill()
                                    .frame(width: 66, height: 66)
                                    .clipped()
                                    .cornerRadius(6)
                                    .overlay(
                                        Text("#\(idx + 1)")
                                            .font(.caption2.bold())
                                            .padding(.horizontal, 4)
                                            .background(Color.black.opacity(0.65))
                                            .foregroundColor(.white),
                                        alignment: .bottomLeading
                                    )
                                Button {
                                    inputPhotos.removeAll { $0.id == item.id }
                                } label: {
                                    Image(systemName: "xmark.circle.fill")
                                        .foregroundColor(.red)
                                        .background(Color.white.clipShape(Circle()))
                                }
                                .padding(2)
                            }
                        }
                    }
                    .padding(.horizontal, 4)
                }
                .frame(height: 70)

                Button("Xóa hết") {
                    inputPhotos.removeAll()
                    rawResult = nil; croppedResult = nil; displayImage = nil
                }
                .buttonStyle(.borderedProminent)
                .tint(.gray)
                .font(.caption)
            }
            .padding(.horizontal, 8)

            // Checkboxes & Stitch button
            HStack {
                Toggle("Cắt viền đen", isOn: $autoCrop)
                    .font(.subheadline)
                Toggle("Cân bằng chân trời", isOn: $waveCorrection)
                    .font(.subheadline)
            }
            .padding(.horizontal, 10)

            Button {
                runStitching()
            } label: {
                Text("Ghép Panorama")
                    .fontWeight(.semibold)
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 8)
            }
            .buttonStyle(.borderedProminent)
            .tint(.purple)
            .disabled(inputPhotos.count < 2 || isProcessing)
            .padding(.horizontal, 8)

            if displayImage != nil {
                HStack(spacing: 6) {
                    Button("Cắt ảnh") {
                        cropLeft = 0.05; cropTop = 0.05; cropRight = 0.95; cropBottom = 0.95
                        showCropSheet = true
                    }
                    Button("Chỉnh màu") {
                        brightness = 0; contrast = 1.0; sharpness = 0.0
                        showPostProcessSheet = true
                    }
                    Button("Lưu ảnh") {
                        saveToPhotos()
                    }
                    Button("Chia sẻ") {
                        if let img = displayImage {
                            shareImageItem = img
                        }
                    }
                }
                .buttonStyle(.borderedProminent)
                .tint(.indigo)
                .font(.caption)
                .padding(.horizontal, 8)
            }
        }
        .padding(.bottom, 8)
        .background(Color(white: 0.07).ignoresSafeArea())
        .photosPicker(isPresented: $showPhotosPicker, selection: $pickerItems, maxSelectionCount: 20, matching: .images)
        .onChange(of: pickerItems) { newItems in
            loadPhotosPickerItems(newItems)
        }
        .fileImporter(isPresented: $showFolderPicker, allowedContentTypes: [.folder]) { result in
            if case .success(let folderURL) = result {
                loadImagesFromFolder(folderURL)
            }
        }
        .sheet(isPresented: $showPostProcessSheet) {
            postProcessView
        }
        .sheet(isPresented: $showCropSheet) {
            manualCropView
        }
        .sheet(item: Binding(
            get: { shareImageItem.map { SelectedPhotoItem(image: $0) } },
            set: { if $0 == nil { shareImageItem = nil } }
        )) { wrapper in
            ActivityView(activityItems: [wrapper.image])
        }
        .alert("Thông báo", isPresented: Binding(
            get: { alertMessage != nil },
            set: { if !$0 { alertMessage = nil } }
        )) {
            Button("Đóng", role: .cancel) {}
        } message: {
            Text(alertMessage ?? "")
        }
    }

    private var postProcessView: some View {
        NavigationStack {
            Form {
                Section("Chỉnh sửa hậu kỳ (Native C++)") {
                    VStack(alignment: .leading) {
                        Text("Độ sáng: \(Int(brightness))")
                        Slider(value: $brightness, in: -100...100, step: 1)
                    }
                    VStack(alignment: .leading) {
                        Text(String(format: "Tương phản: %.2f", contrast))
                        Slider(value: $contrast, in: 0.5...2.0, step: 0.05)
                    }
                    VStack(alignment: .leading) {
                        Text(String(format: "Độ sắc nét: %.2f", sharpness))
                        Slider(value: $sharpness, in: 0.0...1.5, step: 0.05)
                    }
                }
            }
            .navigationTitle("Chỉnh màu")
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Hủy") { showPostProcessSheet = false }
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("Áp dụng") {
                        applyColorAdjustments()
                        showPostProcessSheet = false
                    }
                }
            }
        }
    }

    private var manualCropView: some View {
        NavigationStack {
            VStack(spacing: 12) {
                if let img = displayImage {
                    GeometryReader { geo in
                        let w = geo.size.width
                        let h = geo.size.height
                        ZStack {
                            Image(uiImage: img)
                                .resizable()
                                .scaledToFit()
                                .frame(width: w, height: h)
                            Rectangle()
                                .stroke(Color.green, lineWidth: 2)
                                .frame(width: max(20, (cropRight - cropLeft) * w),
                                       height: max(20, (cropBottom - cropTop) * h))
                                .position(x: ((cropLeft + cropRight) * 0.5) * w,
                                          y: ((cropTop + cropBottom) * 0.5) * h)
                        }
                    }
                    .padding()
                }
                VStack(spacing: 6) {
                    HStack { Text("Trái"); Slider(value: $cropLeft, in: 0...(cropRight - 0.08)) }
                    HStack { Text("Phải"); Slider(value: $cropRight, in: (cropLeft + 0.08)...1.0) }
                    HStack { Text("Trên"); Slider(value: $cropTop, in: 0...(cropBottom - 0.08)) }
                    HStack { Text("Dưới"); Slider(value: $cropBottom, in: (cropTop + 0.08)...1.0) }
                }
                .padding(.horizontal)
            }
            .navigationTitle("Cắt ảnh thủ công")
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Hủy") { showCropSheet = false }
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("Áp dụng") {
                        applyManualCrop()
                        showCropSheet = false
                    }
                }
            }
        }
    }

    private func resetZoom() {
        zoomScale = 1.0; lastZoom = 1.0
        panOffset = .zero; lastPan = .zero
    }

    private func loadPhotosPickerItems(_ items: [PhotosPickerItem]) {
        guard !items.isEmpty else { return }
        isProcessing = true
        loadingMessage = "Đang nạp ảnh..."
        Task {
            var loaded: [SelectedPhotoItem] = []
            for item in items {
                if let data = try? await item.loadTransferable(type: Data.self),
                   let img = UIImage(data: data) {
                    loaded.append(SelectedPhotoItem(image: img))
                }
            }
            await MainActor.run {
                inputPhotos.append(contentsOf: loaded)
                pickerItems.removeAll()
                isProcessing = false
            }
        }
    }

    private func loadImagesFromFolder(_ folderURL: URL) {
        isProcessing = true
        loadingMessage = "Đang quét ảnh trong thư mục..."
        DispatchQueue.global(qos: .userInitiated).async {
            let secured = folderURL.startAccessingSecurityScopedResource()
            defer { if secured { folderURL.stopAccessingSecurityScopedResource() } }

            let exts = Set(["jpg", "jpeg", "png", "webp", "heic"])
            var loaded: [SelectedPhotoItem] = []
            if let urls = try? FileManager.default.contentsOfDirectory(at: folderURL, includingPropertiesForKeys: nil) {
                let imageURLs = urls
                    .filter { exts.contains($0.pathExtension.lowercased()) }
                    .sorted { $0.lastPathComponent.localizedStandardCompare($1.lastPathComponent) == .orderedAscending }
                for url in imageURLs {
                    if let data = try? Data(contentsOf: url), let img = UIImage(data: data) {
                        loaded.append(SelectedPhotoItem(image: img))
                    }
                }
            }
            DispatchQueue.main.async {
                isProcessing = false
                if loaded.isEmpty {
                    alertMessage = "Không tìm thấy ảnh nào trong thư mục đã chọn."
                } else {
                    inputPhotos = loaded
                    rawResult = nil; croppedResult = nil; displayImage = nil
                }
            }
        }
    }

    private func loadSampleImages() {
        let sceneSize = CGSize(width: 1800, height: 600)
        let renderer = UIGraphicsImageRenderer(size: sceneSize)
        let fullScene = renderer.image { ctx in
            let cg = ctx.cgContext
            UIColor(red: 0.12, green: 0.23, blue: 0.54, alpha: 1).setFill()
            cg.fill(CGRect(x: 0, y: 0, width: 1800, height: 360))
            UIColor(red: 0.08, green: 0.50, blue: 0.24, alpha: 1).setFill()
            cg.fill(CGRect(x: 0, y: 360, width: 1800, height: 240))
            UIColor.systemYellow.setFill()
            cg.fillEllipse(in: CGRect(x: 230, y: 80, width: 140, height: 140))

            let buildingColors: [UIColor] = [.systemRed, .systemBlue, .systemOrange, .systemTeal, .systemPurple, .systemPink]
            for (idx, bx) in stride(from: 80, to: 1680, by: 220).enumerated() {
                let bh = CGFloat(150 + (idx % 3) * 45)
                let by = 380 - bh
                buildingColors[idx % buildingColors.count].setFill()
                cg.fill(CGRect(x: CGFloat(bx), y: by, width: 130, height: bh))
                UIColor.yellow.setFill()
                for wx in stride(from: bx + 16, to: bx + 108, by: 28) {
                    for wy in stride(from: Int(by) + 18, to: 360, by: 32) {
                        cg.fill(CGRect(x: wx, y: wy, width: 16, height: 20))
                    }
                }
            }
        }

        var slices: [SelectedPhotoItem] = []
        if let baseCG = fullScene.cgImage {
            for ox in [0, 500, 1000] {
                if let sub = baseCG.cropping(to: CGRect(x: ox, y: 0, width: 800, height: 600)) {
                    slices.append(SelectedPhotoItem(image: UIImage(cgImage: sub)))
                }
            }
        }
        inputPhotos.append(contentsOf: slices)
    }

    private func runStitching() {
        guard inputPhotos.count >= 2 else { return }
        let imgs = inputPhotos.map { $0.image }
        let crop = autoCrop
        let wave = waveCorrection
        isProcessing = true
        loadingMessage = "Đang tự động ghép Panorama..."

        DispatchQueue.global(qos: .userInitiated).async {
            let res = PanoramaBridge.stitchImages(imgs, autoCrop: crop, waveCorrection: wave)
            DispatchQueue.main.async {
                isProcessing = false
                lastDurationMs = res.durationMs
                if res.statusCode == 0, let raw = res.rawImage {
                    rawResult = raw
                    croppedResult = res.croppedImage ?? raw
                    showingCropped = crop
                    displayImage = crop ? croppedResult : rawResult
                    resetZoom()
                } else {
                    alertMessage = "Ghép ảnh thất bại (Mã lỗi: \(res.statusCode)). Hãy chọn ảnh có vùng chồng lấp > 25%."
                }
            }
        }
    }

    private func applyColorAdjustments() {
        let base = showingCropped ? (croppedResult ?? rawResult) : rawResult
        guard let src = base else { return }
        isProcessing = true
        loadingMessage = "Đang áp dụng hậu kỳ..."
        DispatchQueue.global(qos: .userInitiated).async {
            let out = PanoramaBridge.applyPostProcess(src, brightness: brightness, contrast: contrast, sharpness: sharpness)
            DispatchQueue.main.async {
                isProcessing = false
                if let img = out {
                    displayImage = img
                }
            }
        }
    }

    private func applyManualCrop() {
        guard let src = displayImage, let cg = src.cgImage else { return }
        let w = CGFloat(cg.width)
        let h = CGFloat(cg.height)
        let rect = CGRect(
            x: max(0, cropLeft * w),
            y: max(0, cropTop * h),
            width: max(4, (cropRight - cropLeft) * w),
            height: max(4, (cropBottom - cropTop) * h)
        )
        if let cut = cg.cropping(to: rect) {
            let cropped = UIImage(cgImage: cut)
            croppedResult = cropped
            showingCropped = true
            displayImage = cropped
            resetZoom()
        }
    }

    private func saveToPhotos() {
        guard let img = displayImage else { return }
        UIImageWriteToSavedPhotosAlbum(img, nil, nil, nil)
        alertMessage = "Đã lưu ảnh Panorama vào Thư viện Ảnh iPhone!"
    }
}

private extension Color {
    static let deepPurple = Color(red: 0.42, green: 0.25, blue: 0.72)
}
