
#include "ImageLoaderWIC.hpp"

#ifdef _WIN32

#include <Windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <iomanip>
#include <limits>
#include <sstream>
#include <utility>

#pragma comment(lib, "windowscodecs.lib")

using Microsoft::WRL::ComPtr;

namespace {
class ComApartment {
   public:
    ComApartment() noexcept : hr_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}

    ~ComApartment()
    {
        if (SUCCEEDED(hr_))
            CoUninitialize();
    }

    [[nodiscard]] bool valid() const noexcept { return SUCCEEDED(hr_) || hr_ == RPC_E_CHANGED_MODE; }

    [[nodiscard]] HRESULT result() const noexcept { return hr_; }

   private:
    HRESULT hr_;
};

std::string formatHRESULT(HRESULT hr)
{
    std::ostringstream stream;

    stream << "HRESULT 0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << static_cast<unsigned long>(hr);

    return stream.str();
}

bool toWideUTF8(const std::string& input, std::wstring& output)
{
    output.clear();

    if (input.empty())
        return false;

    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), nullptr, 0);

    if (length <= 0)
        return false;

    output.resize(static_cast<size_t>(length));

    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), output.data(), length) ==
           length;
}

bool fail(std::string& err, const char* message, HRESULT hr)
{
    err = message;
    err += ": ";
    err += formatHRESULT(hr);
    return false;
}
}  // namespace

bool loadImageRGBA8_WIC(const std::string& path, ImageRGBA8& out, std::string& err)
{
    out = {};
    err.clear();

    if (path.empty()) {
        err = "WIC: empty image path";
        return false;
    }

    if (path.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        err = "WIC: image path is too long";
        return false;
    }

    // Initialize COM for the current thread.
    ComApartment apartment;

    if (!apartment.valid())
        return fail(err, "WIC: COM initialization failed", apartment.result());

    // Convert UTF-8 path to UTF-16.
    std::wstring widePath;

    if (!toWideUTF8(path, widePath)) {
        err = "WIC: invalid UTF-8 image path: " + path;
        return false;
    }

    // Create WIC imaging factory.
    ComPtr<IWICImagingFactory> factory;

    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));

    if (FAILED(hr))
        return fail(err, "WIC: factory creation failed", hr);

    // Open image file.
    ComPtr<IWICBitmapDecoder> decoder;

    hr = factory->CreateDecoderFromFilename(widePath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder);

    if (FAILED(hr))
        return fail(err, "WIC: failed to open image", hr);

    // Retrieve first frame.
    ComPtr<IWICBitmapFrameDecode> frame;

    hr = decoder->GetFrame(0, &frame);

    if (FAILED(hr))
        return fail(err, "WIC: failed to retrieve image frame", hr);

    // Retrieve dimensions.
    UINT width = 0;
    UINT height = 0;

    hr = frame->GetSize(&width, &height);

    if (FAILED(hr))
        return fail(err, "WIC: failed to retrieve image dimensions", hr);

    if (width == 0 || height == 0) {
        err = "WIC: image has invalid dimensions";
        return false;
    }

    // Validate allocation and CopyPixels limits.
    constexpr size_t channels = 4;

    const size_t maxSize = std::numeric_limits<size_t>::max();

    if (static_cast<size_t>(width) > maxSize / channels) {
        err = "WIC: image stride overflow";
        return false;
    }

    const size_t stride = static_cast<size_t>(width) * channels;

    if (stride > std::numeric_limits<UINT>::max()) {
        err = "WIC: image stride exceeds WIC limits";
        return false;
    }

    if (static_cast<size_t>(height) > maxSize / stride) {
        err = "WIC: image allocation overflow";
        return false;
    }

    const size_t bufferSize = stride * height;

    if (bufferSize > std::numeric_limits<UINT>::max()) {
        err = "WIC: image exceeds CopyPixels buffer limit";
        return false;
    }

    // Convert source format to RGBA8.
    ComPtr<IWICFormatConverter> converter;

    hr = factory->CreateFormatConverter(&converter);

    if (FAILED(hr))
        return fail(err, "WIC: converter creation failed", hr);

    hr =
        converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);

    if (FAILED(hr))
        return fail(err, "WIC: RGBA8 conversion failed", hr);

    // Allocate temporary output.
    ImageRGBA8 image;

    image.width = width;
    image.height = height;
    image.pixels.resize(bufferSize);

    // Copy decoded pixels.
    hr = converter->CopyPixels(nullptr, static_cast<UINT>(stride), static_cast<UINT>(bufferSize), image.pixels.data());

    if (FAILED(hr))
        return fail(err, "WIC: pixel extraction failed", hr);

    // Publish only after successful decoding.
    out = std::move(image);

    return true;
}

#else

bool loadImageRGBA8_WIC(const std::string&, ImageRGBA8& out, std::string& err)
{
    out = {};
    err = "WIC is only available on Windows";
    return false;
}

#endif
