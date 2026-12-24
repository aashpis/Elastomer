#include "Fft.hpp"
#include "Math.hpp"

namespace elasto {
namespace {

using Complex = std::complex<float>;

const std::vector<Complex>& twiddles() {
    static const std::vector<Complex> table = [] {
        std::vector<Complex> t(kMaxFftSize / 2);
        for (size_t k = 0; k < t.size(); ++k) {
            const double angle = -2.0 * 3.14159265358979323846 * static_cast<double>(k) / kMaxFftSize;
            t[k] = Complex(static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle)));
        }
        return t;
    }();
    return table;
}

void reverseBits(Complex* data, int size) {
    for (int i = 1, j = 0; i < size; ++i) {
        int bit = size >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(data[i], data[j]);
    }
}

} // namespace

void fft(Spectrum& spectrum, int size, bool inverse) {
    Complex* const data = spectrum.data();
    const Complex* const table = twiddles().data();
    const float sign = inverse ? -1.0f : 1.0f;

    reverseBits(data, size);
    for (int length = 2; length <= size; length <<= 1) {
        const int half = length / 2, stride = kMaxFftSize / length;
        for (int start = 0; start < size; start += length) {
            for (int k = 0; k < half; ++k) {
                // Written out by hand: std::complex multiplication carries NaN checks that cost a lot here.
                const Complex w = table[k * stride], x = data[start + k + half], u = data[start + k];
                const float wi = w.imag() * sign;
                const Complex v(x.real() * w.real() - x.imag() * wi, x.real() * wi + x.imag() * w.real());
                data[start + k] = u + v;
                data[start + k + half] = u - v;
            }
        }
    }
    if (inverse)
        for (int i = 0; i < size; ++i)
            data[i] /= static_cast<float>(size);
}

} // namespace elasto
