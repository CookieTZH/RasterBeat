#include "rechigros/app/Screens.hpp"

#include "rechigros/app/ScreenCommon.hpp"
#include "rechigros/app/UiLayout.hpp"
#include "rechigros/app/UiStyle.hpp"
#include "rechigros/app/UiWidgets.hpp"
#include "rechigros/platform/Http.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace rechigros::app {
namespace {

constexpr int kRows = 3;
constexpr int kColumns = 4;
constexpr int kPerPage = kRows * kColumns;

struct CommunityItem {
  long long id{};
  std::string name;
  std::string level;
  std::string charter;
  std::string composer;
  std::string illustrator;
  std::string description;
  std::string file;
  std::string illustration;
  double difficulty{};
  double rating{};
  int ratingCount{};
};

struct FetchSlot {
  std::atomic<bool> done{false};
  bool ok{};
  std::string error;
  int page{};
  int count{};
  std::vector<CommunityItem> items;
};

struct DownloadSlot {
  std::atomic<bool> done{false};
  bool ok{};
  std::string error;
  long long id{};
  std::string name;
  std::filesystem::path file;
};

struct DownloadStatus {
  enum class Kind { None, Downloading, Done, Failed };
  Kind kind{Kind::None};
  std::string detail;
};

struct CommunityState {
  bool initialized{};
  bool loading{};
  bool error{};
  std::string errorText;
  std::shared_ptr<FetchSlot> fetchSlot;
  std::vector<CommunityItem> items;
  int count{};
  int apiPage{1};
  int localPage{};
  std::string query;
  char input[256]{};
  bool focusPending{};
  bool searchActive{};
  bool pendingLastLocalPage{};
  long long activeDownloadId{};
  std::shared_ptr<DownloadSlot> downloadSlot;
  std::unordered_map<long long, DownloadStatus> downloads;
};

CommunityState& state() {
  static CommunityState value;
  return value;
}

std::string trim(std::string value) {
  const auto notSpace = [](unsigned char character) {
    return character != ' ' && character != '\t' && character != '\r' && character != '\n';
  };
  const auto begin = std::find_if(value.begin(), value.end(), notSpace);
  const auto end = std::find_if(value.rbegin(), value.rend(), notSpace).base();
  if (begin >= end) return {};
  return std::string(begin, end);
}

std::string urlEncode(const std::string& value) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string encoded;
  encoded.reserve(value.size() * 3);
  for (unsigned char character : value) {
    if ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z')
        || (character >= '0' && character <= '9') || character == '-' || character == '_'
        || character == '.' || character == '~') {
      encoded.push_back(static_cast<char>(character));
    } else {
      encoded.push_back('%');
      encoded.push_back(kHex[character >> 4]);
      encoded.push_back(kHex[character & 0x0FU]);
    }
  }
  return encoded;
}

std::string stringField(const nlohmann::json& object, const char* key) {
  if (!object.is_object()) return {};
  const auto iterator = object.find(key);
  if (iterator == object.end() || !iterator->is_string()) return {};
  return iterator->get<std::string>();
}

double numberField(const nlohmann::json& object, const char* key) {
  if (!object.is_object()) return 0.0;
  const auto iterator = object.find(key);
  if (iterator == object.end() || !iterator->is_number()) return 0.0;
  return iterator->get<double>();
}

std::vector<CommunityItem> parseCharts(const std::string& body, int& count, std::string& error) {
  nlohmann::json root = nlohmann::json::parse(body, nullptr, false);
  if (root.is_discarded() || !root.is_object()) {
    error = "社区返回的数据无法解析";
    return {};
  }
  count = 0;
  if (root.contains("count") && root["count"].is_number()) {
    count = static_cast<int>(root["count"].get<double>());
  }
  const auto results = root.find("results");
  if (results == root.end() || !results->is_array()) {
    error = "社区没有返回谱面列表";
    return {};
  }
  std::vector<CommunityItem> items;
  items.reserve(results->size());
  for (const auto& entry : *results) {
    if (!entry.is_object()) continue;
    CommunityItem item;
    item.id = static_cast<long long>(std::llround(numberField(entry, "id")));
    item.name = stringField(entry, "name");
    item.level = stringField(entry, "level");
    item.charter = stringField(entry, "charter");
    item.composer = stringField(entry, "composer");
    item.illustrator = stringField(entry, "illustrator");
    item.description = stringField(entry, "description");
    item.file = stringField(entry, "file");
    item.illustration = stringField(entry, "illustration");
    item.difficulty = numberField(entry, "difficulty");
    item.rating = numberField(entry, "rating");
    item.ratingCount = static_cast<int>(std::lround(numberField(entry, "ratingCount")));
    if (item.id == 0 || item.file.empty()) continue;
    if (item.name.empty()) item.name = "未命名谱面";
    items.push_back(std::move(item));
  }
  return items;
}

int localPageCount(const CommunityState& current) {
  return std::max(1, static_cast<int>((current.items.size() + kPerPage - 1) / kPerPage));
}

void startFetch(CommunityState& current, const std::string& query, int page,
    bool landOnLastLocalPage) {
  current.loading = true;
  current.error = false;
  current.errorText.clear();
  current.pendingLastLocalPage = landOnLastLocalPage;
  if (page == 1) {
    current.items.clear();
    current.localPage = 0;
  }
  current.query = query;
  std::string url = "https://phira.5wyxi.com/chart?page=" + std::to_string(page);
  if (!query.empty()) url += "&search=" + urlEncode(query);
  auto slot = std::make_shared<FetchSlot>();
  slot->page = page;
  current.fetchSlot = slot;
  std::thread([slot, url]() {
    const auto response = platform::httpGet(url);
    if (!response.ok) {
      slot->error = response.error.empty() ? "无法连接社区" : response.error;
    } else {
      try {
        slot->items = parseCharts(response.body, slot->count, slot->error);
        slot->ok = slot->error.empty();
      } catch (const std::exception& exception) {
        slot->error = std::string("解析社区数据失败: ") + exception.what();
      }
    }
    slot->done.store(true, std::memory_order_release);
  }).detach();
}

void pollFetch(CommunityState& current) {
  if (!current.fetchSlot || !current.fetchSlot->done.load(std::memory_order_acquire)) return;
  auto slot = std::move(current.fetchSlot);
  current.loading = false;
  if (!slot->ok) {
    current.error = true;
    current.errorText = slot->error;
    return;
  }
  current.error = false;
  current.items = std::move(slot->items);
  current.count = slot->count;
  current.apiPage = slot->page;
  if (current.pendingLastLocalPage) {
    current.localPage = std::max(0, localPageCount(current) - 1);
  } else if (slot->page == 1) {
    current.localPage = 0;
  } else {
    current.localPage = 0;
  }
  current.pendingLastLocalPage = false;
}

void pollDownload(AppContext& context, CommunityState& current) {
  if (!current.downloadSlot || !current.downloadSlot->done.load(std::memory_order_acquire)) return;
  auto slot = std::move(current.downloadSlot);
  current.activeDownloadId = 0;
  if (!slot->ok) {
    auto& status = current.downloads[slot->id];
    status.kind = DownloadStatus::Kind::Failed;
    status.detail = slot->error;
    notify(context, "下载失败: " + slot->error);
    return;
  }
  try {
    (void)context.library.importZip(slot->file, true);
    auto& status = current.downloads[slot->id];
    status.kind = DownloadStatus::Kind::Done;
    status.detail.clear();
    notify(context, "已安装: " + slot->name);
  } catch (const std::exception& exception) {
    auto& status = current.downloads[slot->id];
    status.kind = DownloadStatus::Kind::Failed;
    status.detail = exception.what();
    notify(context, std::string("导入失败: ") + exception.what());
  }
}

void startDownload(AppContext& context, CommunityState& current, const CommunityItem& item) {
  if (current.activeDownloadId != 0) {
    notify(context, "正在下载另一首，请稍候");
    return;
  }
  auto& status = current.downloads[item.id];
  if (status.kind == DownloadStatus::Kind::Done) return;
  status.kind = DownloadStatus::Kind::Downloading;
  status.detail.clear();
  current.activeDownloadId = item.id;
  const auto destination = context.dataRoot / "community"
      / (std::to_string(item.id) + ".zip");
  auto slot = std::make_shared<DownloadSlot>();
  slot->id = item.id;
  slot->name = item.name;
  slot->file = destination;
  current.downloadSlot = slot;
  const std::string url = item.file;
  std::thread([slot, url, destination]() {
    std::string error;
    slot->ok = platform::httpDownload(url, destination, error);
    slot->error = error;
    slot->done.store(true, std::memory_order_release);
  }).detach();
}

ui::Color accentFor(const CommunityItem& item) {
  if (item.level.rfind("AT", 0) == 0) return ui::argb(0xFFFF6B7AU);
  if (item.level.rfind("IN", 0) == 0) return ui::argb(0xFF56D6C9U);
  if (item.level.rfind("HD", 0) == 0) return ui::argb(0xFF6AA9FFU);
  if (item.level.rfind("EZ", 0) == 0) return ui::argb(0xFF73D98BU);
  return ui::argb(0xFF86A7C7U);
}

bool actionButton(const char* id, const ui::Box& box, const char* label, bool enabled,
    bool primary, float fontSizeDp = 12.0F) {
  ui::PanelStyle style = ui::rectPanel(primary ? ui::argb(0xDD3A485AU) : ui::argb(0xAA1A2330U),
      enabled ? ui::argb(0x66FFFFFFU) : ui::argb(0x1FFFFFFFU));
  style.strokeWidthDp = 1.0F;
  const ui::Interaction interaction =
      enabled ? ui::panelInteraction(id, ui::canvas(), box, style) : ui::Interaction{};
  if (!enabled) style.fill = ui::argb(0x6610141AU);
  ui::drawPanelShape(ui::paint(), ui::canvas(), box, style);
  ui::TextStyle text;
  text.sizeDp = fontSizeDp;
  text.bold = primary;
  text.color = enabled ? ui::argb(0xFFF3F7FBU) : ui::argb(0x55758294U);
  text.align = ui::HAlign::Center;
  text.valign = ui::VAlign::Middle;
  ui::drawLabel(ui::paint(), ui::canvas(), box, label, text, 0.0);
  return interaction.pressed;
}

} // namespace

void drawCommunityScreen(AppContext& context) {
  CommunityState& current = state();
  const ui::Canvas canvas = ui::canvas();
  const ui::Point viewport(canvas.viewport.x, canvas.viewport.y);
  ui::Paint* drawList = ui::paint();
  ui::drawBackdrop(drawList, viewport, context.nowSec);
  drawList->fillRect(ui::Point(0.0F, 0.0F), viewport, ui::color(4, 8, 13, 178));

  if (!current.initialized) {
    current.initialized = true;
    startFetch(current, std::string(), 1, false);
  }
  pollFetch(current);
  pollDownload(context, current);

  // ---- top bar ----
  {
    const ui::Box backBox{10.0F, 10.0F, 56.0F, 42.0F};
    ui::PanelStyle style = ui::edgePlate(true);
    style.fill = ui::argb(0xAA101720U);
    style.stroke = ui::argb(0x55FFFFFFU);
    const auto interaction = ui::panelInteraction("##community_back", canvas, backBox, style);
    const std::uint64_t icon = assetTexture(context, "res/return.png", 96);
    ui::drawIconPlate(drawList, canvas, backBox, style, icon,
        static_cast<int>(context.textures.width(icon)),
        static_cast<int>(context.textures.height(icon)), 12.0F, 8.0F, 1.0F);
    if (interaction.pressed) {
      navigateTo(context, Screen::Home);
      return;
    }
    ui::TextStyle title;
    title.sizeDp = 25.0F;
    title.bold = true;
    title.align = ui::HAlign::Left;
    ui::drawLabel(drawList, canvas, ui::Box{64.0F, 4.0F, 390.0F, 36.0F}, "社区谱面", title,
        context.nowSec);
    ui::TextStyle subtitle;
    subtitle.sizeDp = 11.0F;
    subtitle.color = ui::argb(0xFFA9B4C2U);
    ui::drawLabel(drawList, canvas, ui::Box{65.0F, 34.0F, 390.0F, 18.0F},
        "Phira 社区 · 在线下载", subtitle, context.nowSec);
  }

  // ---- search ----
  bool searchPressed = false;
  bool submitted = false;
  {
    const ui::Box fieldBox{430.0F, 9.0F, 660.0F, 41.0F};
    ui::PanelStyle style = ui::rectPanel(ui::argb(0xCC141C27U), ui::argb(0x66FFFFFFU));
    style.strokeWidthDp = 1.0F;
    ui::drawPanelShape(drawList, canvas, fieldBox, style);
    const ui::PxRect pixels = ui::toPixels(canvas, fieldBox);
    const ui::Rect fieldRect{{pixels.min.x + canvas.dp(10.0F), pixels.min.y + canvas.dp(2.0F)},
        {pixels.max.x - canvas.dp(10.0F), pixels.max.y - canvas.dp(2.0F)}};
    if (current.input[0] == '\0') {
      ui::TextStyle placeholder;
      placeholder.sizeDp = 13.0F;
      placeholder.color = ui::argb(0x99758294U);
      placeholder.align = ui::HAlign::Left;
      placeholder.paddingLeftDp = 10.0F;
      ui::drawLabel(drawList, canvas, ui::Box{fieldBox.x0, fieldBox.y0, fieldBox.x1, fieldBox.y1},
          "搜索曲名、曲师或谱师", placeholder, context.nowSec);
    }
    const auto result = ui::textField("##community_search", fieldRect, current.input,
        sizeof(current.input), canvas.dp(14.0F), false, current.focusPending,
        ui::argb(0xFFF3F7FBU));
    current.focusPending = false;
    current.searchActive = result.active;
    submitted = result.submitted;
    searchPressed = actionButton("##community_search_button",
        ui::Box{666.0F, 9.0F, 722.0F, 41.0F}, "搜索", true, true, 12.0F);
  }
  if (searchPressed || submitted) {
    const std::string query = trim(current.input);
    startFetch(current, query, 1, false);
  }

  // ---- result summary ----
  {
    ui::TextStyle summary;
    summary.sizeDp = 11.0F;
    summary.color = ui::argb(0xFFA9B4C2U);
    char buffer[128];
    const int batchBase = (current.apiPage - 1) * 30;
    const int localStart = current.localPage * kPerPage;
    const int first = current.items.empty() ? 0 : batchBase + localStart + 1;
    const int shown = current.items.empty()
        ? 0
        : std::min(kPerPage, static_cast<int>(current.items.size()) - localStart);
    const int last = first + std::max(0, shown - 1);
    std::snprintf(buffer, sizeof(buffer), "共 %d 条 · 显示 %d–%d", current.count, first, last);
    ui::drawLabel(drawList, canvas, ui::Box{14.0F, 45.0F, 360.0F, 20.0F}, buffer, summary,
        context.nowSec);
    if (current.loading) {
      ui::TextStyle loading = summary;
      loading.color = ui::argb(0xFFFFD166U);
      loading.align = ui::HAlign::Right;
      ui::drawLabel(drawList, canvas, ui::Box{430.0F, 45.0F, 720.0F, 20.0F}, "正在加载…", loading,
          context.nowSec);
    } else if (current.error) {
      ui::TextStyle error = summary;
      error.color = ui::argb(0xFFFF6B7AU);
      error.align = ui::HAlign::Right;
      ui::drawLabel(drawList, canvas, ui::Box{330.0F, 45.0F, 720.0F, 20.0F},
          current.errorText.c_str(), error, context.nowSec);
    }
  }

  // ---- cards ----
  constexpr float kCardWidth = 167.0F;
  constexpr float kCardHeight = 96.0F;
  constexpr float kGap = 10.0F;
  constexpr float kLeft = 16.0F;
  constexpr float kTop = 66.0F;
  const int firstIndex = current.localPage * kPerPage;
  if (current.items.empty()) {
    ui::TextStyle empty;
    empty.sizeDp = 18.0F;
    empty.color = ui::argb(0xFFA9B4C2U);
    empty.align = ui::HAlign::Center;
    empty.valign = ui::VAlign::Middle;
    ui::drawLabel(drawList, canvas, ui::Box{100.0F, 160.0F, 630.0F, 240.0F},
        current.loading ? "正在从 Phira 社区读取谱面…" : "没有找到谱面，试试其他关键词",
        empty, context.nowSec);
    if (current.error && !current.loading) {
      if (actionButton("##community_retry", ui::Box{310.0F, 260.0F, 420.0F, 296.0F}, "重试", true,
              true, 13.0F)) {
        startFetch(current, current.query, current.apiPage, false);
      }
    }
  } else {
    for (int index = 0; index < kPerPage; ++index) {
      const int itemIndex = firstIndex + index;
      if (itemIndex >= static_cast<int>(current.items.size())) break;
      const CommunityItem& item = current.items[static_cast<std::size_t>(itemIndex)];
      const int column = index % kColumns;
      const int row = index / kColumns;
      const float x0 = kLeft + column * (kCardWidth + kGap);
      const float y0 = kTop + row * (kCardHeight + kGap);
      const ui::Box cardBox{x0, y0, x0 + kCardWidth, y0 + kCardHeight};
      ui::PanelStyle card = ui::rectPanel(ui::argb(0xB2141C27U), ui::argb(0x3DFFFFFFU));
      card.strokeWidthDp = 1.0F;
      card.skewDegrees = 0.0F;
      card.accentEdge = 1;
      card.accent = accentFor(item);
      card.accentWidthDp = 3.0F;
      ui::drawPanelShape(drawList, canvas, cardBox, card);

      ui::TextStyle level;
      level.sizeDp = 10.5F;
      level.bold = true;
      level.color = accentFor(item);
      level.align = ui::HAlign::Right;
      level.ellipsize = true;
      ui::drawLabel(drawList, canvas,
          ui::Box{x0 + kCardWidth - 76.0F, y0 + 5.0F, x0 + kCardWidth - 7.0F, y0 + 27.0F},
          item.level.empty() ? "Lv.?" : item.level.c_str(), level, context.nowSec);

      ui::TextStyle title;
      title.sizeDp = 14.0F;
      title.bold = true;
      title.ellipsize = true;
      ui::drawLabel(drawList, canvas,
          ui::Box{x0 + 12.0F, y0 + 5.0F, x0 + kCardWidth - 80.0F, y0 + 28.0F},
          item.name.c_str(), title, context.nowSec);

      ui::TextStyle line;
      line.sizeDp = 10.5F;
      line.color = ui::argb(0xFFA9B4C2U);
      line.ellipsize = true;
      const std::string composer = "曲：" + (item.composer.empty() ? std::string("未知") : item.composer);
      const std::string charter = "谱：" + (item.charter.empty() ? std::string("未知") : item.charter);
      ui::drawLabel(drawList, canvas,
          ui::Box{x0 + 12.0F, y0 + 28.0F, x0 + kCardWidth - 10.0F, y0 + 45.0F},
          composer.c_str(), line, context.nowSec);
      ui::drawLabel(drawList, canvas,
          ui::Box{x0 + 12.0F, y0 + 43.0F, x0 + kCardWidth - 10.0F, y0 + 60.0F},
          charter.c_str(), line, context.nowSec);

      ui::TextStyle rating;
      rating.sizeDp = 9.5F;
      rating.color = ui::argb(0xFF758294U);
      rating.fitWidth = false;
      char ratingBuffer[64];
      if (item.rating > 0.0) {
        std::snprintf(ratingBuffer, sizeof(ratingBuffer), "★ %.2f", item.rating);
      } else {
        std::snprintf(ratingBuffer, sizeof(ratingBuffer), "%zu 评", static_cast<std::size_t>(item.ratingCount));
      }
      ui::drawLabel(drawList, canvas,
          ui::Box{x0 + 12.0F, y0 + 69.0F, x0 + 112.0F, y0 + 86.0F}, ratingBuffer, rating,
          context.nowSec);

      const auto found = current.downloads.find(item.id);
      const DownloadStatus status =
          found == current.downloads.end() ? DownloadStatus{} : found->second;
      const char* label = "下载";
      bool enabled = true;
      if (status.kind == DownloadStatus::Kind::Downloading) {
        label = "下载中";
        enabled = false;
      } else if (status.kind == DownloadStatus::Kind::Done) {
        label = "已安装";
        enabled = false;
      } else if (status.kind == DownloadStatus::Kind::Failed) {
        label = "重试";
      }
      char buttonId[48];
      std::snprintf(buttonId, sizeof(buttonId), "##community_dl_%lld", item.id);
      const bool pressed = actionButton(buttonId,
          ui::Box{x0 + kCardWidth - 74.0F, y0 + 64.0F, x0 + kCardWidth - 10.0F, y0 + 88.0F},
          label, enabled, false, 10.5F);
      if (pressed) startDownload(context, current, item);
    }
  }

  // ---- pagination ----
  {
    const int batchCount = (current.count + 29) / 30;
    const int lastBatchCount = current.count - (batchCount - 1) * 30;
    const int pagesPerBatch = (30 + kPerPage - 1) / kPerPage;
    const int totalPages = batchCount <= 0
        ? 1
        : (batchCount - 1) * pagesPerBatch + (lastBatchCount + kPerPage - 1) / kPerPage;
    const int displayPage = (current.apiPage - 1) * pagesPerBatch + current.localPage + 1;
    const bool hasPrevious = current.localPage > 0 || current.apiPage > 1;
    const bool hasNext = current.localPage + 1 < localPageCount(current)
        || current.apiPage * 30 < current.count;
    if (actionButton("##community_prev", ui::Box{252.0F, 380.0F, 336.0F, 408.0F}, "上一页",
            hasPrevious && !current.loading, false, 11.5F)) {
      if (current.localPage > 0) {
        --current.localPage;
      } else if (current.apiPage > 1) {
        startFetch(current, current.query, current.apiPage - 1, true);
      }
    }
    ui::TextStyle pageText;
    pageText.sizeDp = 11.0F;
    pageText.color = ui::argb(0xFFA9B4C2U);
    pageText.align = ui::HAlign::Center;
    pageText.valign = ui::VAlign::Middle;
    char pageBuffer[64];
    std::snprintf(pageBuffer, sizeof(pageBuffer), "%d / %d", displayPage, totalPages);
    ui::drawLabel(drawList, canvas, ui::Box{340.0F, 380.0F, 438.0F, 408.0F}, pageBuffer,
        pageText, context.nowSec);
    if (actionButton("##community_next", ui::Box{442.0F, 380.0F, 526.0F, 408.0F}, "下一页",
            hasNext && !current.loading, false, 11.5F)) {
      if (current.localPage + 1 < localPageCount(current)) {
        ++current.localPage;
      } else if (current.apiPage * 30 < current.count) {
        startFetch(current, current.query, current.apiPage + 1, false);
      }
    }
  }
}

} // namespace rechigros::app
