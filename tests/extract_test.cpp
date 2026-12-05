// Tests of The Collection's extractor with synthetic data (no game files).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "extractor/formats.h"
#include "extractor/pr2_formats.h"
#include "extractor/se_formats.h"

namespace {

int failures = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAILED: %s\n", what);
    ++failures;
  }
}

using piu::extract::Bytes;

void put32(Bytes& b, std::size_t at, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}

// The 3rd's cipher: XOR with 0xD2, plus 0x95 per byte.
void cipher(std::uint8_t* p, std::size_t n) {
  std::uint8_t k = 0xD2;
  for (std::size_t i = 0; i < n; ++i, k = static_cast<std::uint8_t>(k + 0x95)) p[i] ^= k;
}

void test_res_v2() {
  Bytes d(20 + 28, 0);
  std::memcpy(d.data(), "RES\0", 4);
  put32(d, 4, 2);
  put32(d, 8, 1);
  put32(d, 12, 3);
  std::memcpy(&d[20], "A.SPR", 5);
  put32(d, 20 + 16, 3);
  put32(d, 20 + 20, 0);
  cipher(&d[20], 28);
  Bytes file = {'T', 'Y', 'P'};
  cipher(file.data(), file.size());
  d.insert(d.end(), file.begin(), file.end());
  Bytes copy = d;
  const auto entries = piu::extract::parse_res(d);
  check(entries && entries->size() == 1, "one entry");
  check(entries && (*entries)[0].name == "A.SPR", "name decrypted");
  check(entries && std::memcmp(&d[(*entries)[0].offset], "TYP", 3) == 0, "file decrypted");
  copy[4] = 1;
  check(!piu::extract::parse_res(copy).has_value(), "rejects version 1");
  copy[4] = 2;
  copy.pop_back();
  check(!piu::extract::parse_res(copy).has_value(), "rejects a size that does not fit");
}

Bytes make_not() {
  Bytes d(8 + 128, 0);
  put32(d, 0, 2);
  const float bpm[4] = {146.1f, 180.2f, 195.0f, 120.0f};
  std::memcpy(&d[8], bpm, 16);
  put32(d, 8 + 0x10, 0);
  put32(d, 8 + 0x14, 502);
  put32(d, 8 + 0x18, 490);
  put32(d, 8 + 0x20, 4200);
  put32(d, 8 + 0x24, 10000);
  put32(d, 8 + 0x30, 4);
  put32(d, 8 + 0x34, 4);
  put32(d, 8 + 0x38, 33);
  d[8 + 0x7C] = 0x10;
  d[8 + 0x7E] = 0x20;
  Bytes rec = {5, 0, 0x00, 0x88, 0xFF, 0x07, 0x08, 0x00};  // row 5: columns 0 and 4; row 2047: column 12
  cipher(rec.data(), rec.size());
  d.insert(d.end(), rec.begin(), rec.end());
  return d;
}

void test_not_chart() {
  const Bytes d = make_not();
  const std::string json = piu::extract::not_to_json(d, "MIX7_1.NOT");
  check(!json.empty(), "valid chart");
  check(json.find("\"bpm\":[146.1,180.2,195,120]") != std::string::npos, "four bpm (the PREX copies four)");
  check(json.find("\"start\":[0,502,490,0]") != std::string::npos, "start by stretch");
  check(json.find("\"change\":[4200,10000,0,0]") != std::string::npos, "bpm changes");
  check(json.find("\"rows_per_beat\":4") != std::string::npos, "rows by time");
  check(json.find("\"cd_track\":33") != std::string::npos, "track");
  check(json.find("\"last_row\":[16,32]") != std::string::npos, "last row per player");
  check(json.find("{\"row\":5,\"cells\":\"1000100000000\"}") != std::string::npos, "row 5");
  check(json.find("{\"row\":2047,\"cells\":\"0000000000001\"}") != std::string::npos, "row 2047");
  Bytes bad = d;
  bad.pop_back();
  check(piu::extract::not_to_json(bad, "x").empty(), "rejects a size that does not fit");
  bad = d;
  bad[136] ^= 0x08;  // row 5 -> row 13: still valid
  check(!piu::extract::not_to_json(bad, "x").empty(), "another row is still valid");
  bad = d;
  bad[136 + 2] ^= 0x01;  // the mask's low bit
  check(piu::extract::not_to_json(bad, "x").empty(), "rejects bits outside the 13 columns");
}

void test_intro_sheet() {
  // Two frames of one 8x8 block each: the sheet is 16 frames wide, one row.
  const Bytes ptx = {'P', 'T', 'X', 0, 0, 1, 1, 0, 1, 0, 0x81, 0, 50, 0, 0, 0, 0x28, 0x00, 0x00};
  Bytes d(12 + 8, 0);
  std::memcpy(d.data(), "PTX\0", 4);
  put32(d, 4, 2);
  put32(d, 8, static_cast<std::uint32_t>(ptx.size() * 2));
  put32(d, 12, 0);
  put32(d, 16, static_cast<std::uint32_t>(ptx.size()));
  d.insert(d.end(), ptx.begin(), ptx.end());
  d.insert(d.end(), ptx.begin(), ptx.end());
  const auto sheet = piu::extract::intro_sheet(d);
  check(sheet && sheet->width == 8 * 16 && sheet->height == 8, "a sheet of 16 columns");
  // 128 in 565: red and blue end at 132, green at 130.
  check(sheet && sheet->pixels[0] == 132 && sheet->pixels[1] == 130 && sheet->pixels[8 * 3] == 132, "both frames, in 565");
  Bytes same = d;
  same.resize(same.size() - ptx.size());  // both frames start at the same place
  put32(same, 8, static_cast<std::uint32_t>(ptx.size()));
  put32(same, 12, 0);
  put32(same, 16, 0);
  const auto shared = piu::extract::intro_sheet(same);
  check(shared && shared->pixels[8 * 3] == 132, "a frame with the next one's offset looks the same");
  d.pop_back();
  check(!piu::extract::intro_sheet(d).has_value(), "rejects a size that does not fit");
}

}  // namespace

void test_tunnel() {
  // T01: one vertex, one texture coordinate, one triangle in two parts; the parts take the
  // program's textures (wav02, b_w), not the names in the file. The camera keys are x 0.1.
  std::vector<Bytes> models(19, Bytes(60, 0));
  Bytes& t01 = models[0];
  t01.assign(60, 0);
  put32(t01, 0, 1);   // vertices
  put32(t01, 4, 1);   // texture coordinates
  put32(t01, 16, 1);  // polygons
  put32(t01, 20, 2);  // elements
  const auto f32 = [](Bytes& b, float v) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, 4);
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
  };
  f32(t01, 1.5f), f32(t01, 2.0f), f32(t01, 3.0f);   // vertex
  f32(t01, 0.25f), f32(t01, 0.5f), f32(t01, 0.0f);  // texture coordinate
  t01.resize(t01.size() + 36, 0);                   // polygon 0: all zero
  for (int e = 0; e < 2; ++e) {
    const std::size_t at = t01.size();
    t01.resize(at + 88 + 72, 0);
    put32(t01, at, 1);
    std::memcpy(&t01[at + 4 + 0x14], "light04", 7);  // what the file names
    put32(t01, at + 88 + 64, 0);
    put32(t01, at + 88 + 68, e == 0 ? 1 : 0);
  }
  Bytes camera = {1, 0};
  for (float v : {10.0f, 20.0f, 30.0f, 0.0f, 0.0f, 5.0f}) f32(camera, v);
  const std::string json = piu::extract::tunnel_to_json(models, camera);
  check(!json.empty(), "valid tunnel");
  check(json.find("\"camera\":[[1,2,3,0,0,0.5]]") != std::string::npos, "camera times 0.1");
  check(json.find("{\"material\":\"wav02\",\"faces\":[[0,0,0,0,0,0]]}") != std::string::npos, "part 1: wav02");
  check(json.find("{\"material\":\"b_w\",\"faces\":[]}") != std::string::npos, "part 2: b_w");
  check(json.find("light04\":\"tex1/light04\"") != std::string::npos, "textures of TEX1.DAT");
  models[1].resize(59);
  check(piu::extract::tunnel_to_json(models, camera).empty(), "damaged model");
}


// The Premiere 2's lock: two of the challenges its program keeps, with the answers it expects.
void test_pr2_lock() {
  const piu::extract::Pr2Lock lock({0xFC, 0x03, 0xE1, 0x20, 0x38, 0x78, 0x70, 0xF0});
  const std::uint8_t in1[7] = {0xfa, 0xd5, 0x41, 0x6f, 0x79, 0x71, 0x4c};
  const std::uint8_t want1[7] = {0x55, 0x55, 0xab, 0x02, 0xff, 0x41, 0x15};
  const std::uint8_t in2[5] = {0x06, 0x6c, 0x39, 0x84, 0x6d};
  const std::uint8_t want2[5] = {0x55, 0xbd, 0xea, 0xa6, 0xff};
  std::uint8_t got[7];
  lock.answer(in1, 7, got);
  check(std::memcmp(got, want1, 7) == 0, "CAT702: challenge 1");
  lock.answer(in2, 5, got);
  check(std::memcmp(got, want2, 5) == 0, "CAT702: challenge 2");
}

// A RES v3 made here: one file, its 16-byte key, the stream that rises by 0x54.
void test_res_v3() {
  const piu::extract::Pr2Lock lock({0xFC, 0x03, 0xE1, 0x20, 0x38, 0x78, 0x70, 0xF0});
  const std::string text = "TYPE TILE\r\nNUM 1\r\nT a.tga 0 0 256 256 0 0 256 256\r\n";
  Bytes d(24 + 44, 0);
  std::memcpy(d.data(), "RES\0", 4);
  put32(d, 4, 3);
  put32(d, 8, 1);
  std::memcpy(&d[24], "A.SPR", 5);
  put32(d, 24 + 16, static_cast<std::uint32_t>(text.size()));
  put32(d, 24 + 20, 0);
  std::uint32_t a = 1, b = 0;
  for (unsigned char c : text) { a = (a + c) % 65521; b = (b + a) % 65521; }
  put32(d, 24 + 24, b << 16 | a);
  for (int i = 0; i < 16; ++i) d[24 + 28 + i] = static_cast<std::uint8_t>(i * 37 + 5);
  std::uint8_t t[16];
  lock.answer(&d[24 + 28], 16, t);
  for (std::size_t i = 0; i < text.size(); ++i) {
    d.push_back(static_cast<std::uint8_t>(text[i]) ^ t[i & 15]);
    t[i & 15] = static_cast<std::uint8_t>(t[i & 15] + 0x54);
  }
  std::uint8_t k = 0x5C;
  for (std::size_t i = 24; i < 24 + 44; ++i, k = static_cast<std::uint8_t>(k + 0xC1)) d[i] ^= k;
  Bytes copy = d;
  const auto entries = piu::extract::parse_res3(d, lock);
  check(entries && entries->size() == 1 && (*entries)[0].name == "A.SPR", "RES v3: entry");
  check(entries && std::memcmp(&d[(*entries)[0].offset], text.data(), text.size()) == 0, "RES v3: file decrypted");
  copy.back() ^= 1;
  check(!piu::extract::parse_res3(copy, lock).has_value(), "RES v3: rejects a bad Adler-32");
}

int main() {
  test_pr2_lock();
  test_res_v3();
  test_tunnel();
  test_res_v2();
  test_not_chart();
  test_intro_sheet();
  if (failures != 0) {
    std::printf("%d failures\n", failures);
    return EXIT_FAILURE;
  }
  std::printf("extract_test: all good\n");
  return EXIT_SUCCESS;
}
