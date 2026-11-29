// Gallery screen: paged thumbnails and load/delete confirmations.

#include "ui/ui.h"

#include <cstdio>
#include <cstring>

#include "display/gfx.h"
#include "ui_draw.h"

namespace paint {

using namespace ui_draw;

void Ui::setGalleryFiles(const char* const* names, int count) {
  if (count < 0) {
    count = 0;
  }
  if (count > kMaxPaintFiles) {
    count = kMaxPaintFiles;
  }
  storageFileCount_ = count;

  galleryCount_ = 0;
  for (int i = 0; i < count; ++i) {
    if (!names || !names[i] || !*names[i]) {
      continue;
    }
    std::snprintf(galleryNames_[galleryCount_], kPaintFileNameSize, "%s", names[i]);
    ++galleryCount_;
  }

  const int pages = ui_layout::galleryPageCount(galleryCount_);
  if (galleryPage_ >= pages) {
    galleryPage_ = pages - 1;
  }
  if (galleryPage_ < 0) {
    galleryPage_ = 0;
  }
  if (gallerySelected_ >= galleryCount_) {
    gallerySelected_ = -1;
    galleryDialog_ = GalleryDialog::None;
  }
  if (screen_ == Screen::Gallery) {
    dirty_.add(ui_layout::kScreen);
  }
}

const char* Ui::selectedGalleryName() const {
  if (gallerySelected_ < 0 || gallerySelected_ >= galleryCount_) {
    return "";
  }
  return galleryNames_[gallerySelected_];
}

void Ui::setGalleryDialog(GalleryDialog next) {
  if (galleryDialog_ == next) {
    return;
  }
  galleryDialog_ = next;
  dirty_.add(ui_layout::kScreen);
}

void Ui::updateGallery(const TouchFrame& frame) {
  if (galleryDialog_ != GalleryDialog::None) {
    if (!frame.tap) {
      return;
    }
    const Point p{frame.x, frame.y};
    if (ui_layout::kGalleryCancel.contains(p)) {
      setGalleryDialog(GalleryDialog::None);
    } else if (galleryDialog_ == GalleryDialog::Load &&
               ui_layout::kGalleryOpen.contains(p)) {
      pushRequest(UiRequestKind::Load, selectedGalleryName());
      setGalleryDialog(GalleryDialog::None);
    } else if (galleryDialog_ == GalleryDialog::Delete &&
               ui_layout::kGalleryDelete.contains(p)) {
      pushRequest(UiRequestKind::Delete, selectedGalleryName());
      setGalleryDialog(GalleryDialog::None);
    }
    return;
  }

  const Point p{frame.x, frame.y};

  // A long press selects a file for deletion; a normal tap opens the load
  // confirmation. Keeping deletion behind a long press prevents accidental
  // data loss from a single tap.
  if (frame.longPress) {
    const int slot = ui_layout::hitGalleryItem(p);
    const int index = galleryPage_ * ui_layout::kGalleryPerPage + slot;
    if (slot >= 0 && index >= 0 && index < galleryCount_) {
      gallerySelected_ = index;
      setGalleryDialog(GalleryDialog::Delete);
    }
    return;
  }

  if (!frame.tap) {
    return;
  }

  if (ui_layout::kGalleryPrev.contains(p)) {
    if (galleryPage_ > 0) {
      --galleryPage_;
      dirty_.add(ui_layout::kScreen);
    }
    return;
  }

  if (ui_layout::kGalleryNext.contains(p)) {
    if (galleryPage_ + 1 < ui_layout::galleryPageCount(galleryCount_)) {
      ++galleryPage_;
      dirty_.add(ui_layout::kScreen);
    }
    return;
  }

  const int slot = ui_layout::hitGalleryItem(p);
  const int index = galleryPage_ * ui_layout::kGalleryPerPage + slot;
  if (slot >= 0 && index >= 0 && index < galleryCount_) {
    gallerySelected_ = index;
    setGalleryDialog(GalleryDialog::Load);
  }
}

void Ui::drawGallery(uint16_t* fb, int fbWidth, const Rect& clip) {
  if (galleryCount_ == 0) {
    drawTextCentered(fb, fbWidth, clip, {0, 170, 320, 32}, "No drawings yet",
                     kTextDim, 3);
    drawTextCentered(fb, fbWidth, clip, {0, 218, 320, 24},
                     "Save a drawing to see it here", kTextDim, 2);
    return;
  }

  for (int slot = 0; slot < ui_layout::kGalleryPerPage; ++slot) {
    const int index = galleryPage_ * ui_layout::kGalleryPerPage + slot;
    if (index >= galleryCount_) {
      break;
    }

    const Rect r = ui_layout::kGalleryItems[slot];
    const bool selected =
        galleryDialog_ != GalleryDialog::None && gallerySelected_ == index;
    gfx::fillRect(fb, fbWidth, clip, r, kButton);
    gfx::drawRect(fb, fbWidth, clip, r, selected ? kAccent : kButtonBorder);

    const Rect thumbnail{static_cast<int16_t>(r.x + 4),
                         static_cast<int16_t>(r.y + 4),
                         static_cast<int16_t>(r.w - 8),
                         static_cast<int16_t>(r.h - 26)};
    const bool drew = thumbnailRenderer_ &&
                      thumbnailRenderer_(thumbnailContext_, fb, fbWidth, clip,
                                         thumbnail, galleryNames_[index]);
    if (!drew) {
      gfx::fillRect(fb, fbWidth, clip, thumbnail, kSheetItem);
      drawTextCentered(fb, fbWidth, clip, thumbnail, "Preview", kTextDim, 2);
    }

    char label[16];
    std::snprintf(label, sizeof(label), "%s", galleryNames_[index]);
    char* dot = std::strrchr(label, '.');
    if (dot && dot != label) {
      *dot = '\0';
    }
    if (std::strlen(label) > 12) {
      label[12] = '\0';
    }
    drawTextCentered(fb, fbWidth, clip,
                     {r.x, static_cast<int16_t>(r.y + r.h - 20), r.w, 20},
                     label, kText, 2);
  }

  const int pages = ui_layout::galleryPageCount(galleryCount_);
  const bool canPrev = galleryPage_ > 0;
  const bool canNext = galleryPage_ + 1 < pages;

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kGalleryPrev, false, false,
                  !canPrev);
  drawArrowIcon(fb, fbWidth, clip, ui_layout::kGalleryPrev, false,
                canPrev ? kText : kDisabled);
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kGalleryNext, false, false,
                  !canNext);
  drawArrowIcon(fb, fbWidth, clip, ui_layout::kGalleryNext, true,
                canNext ? kText : kDisabled);

  char page[20];
  std::snprintf(page, sizeof(page), "%d / %d", galleryPage_ + 1, pages);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kGalleryPageLabel, page,
                   kTextDim, 2);
}

void Ui::drawGalleryDialog(uint16_t* fb, int fbWidth, const Rect& clip) {
  if (galleryDialog_ == GalleryDialog::None || gallerySelected_ < 0 ||
      gallerySelected_ >= galleryCount_) {
    return;
  }

  // Modal dimming: the gallery remains visible as a dark backdrop, but the
  // confirmation panel and its two actions are clearly the focus.
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kScreen, kModalDim);
  const Rect panel = ui_layout::kGalleryDialogPanel;
  gfx::fillRect(fb, fbWidth, clip, panel, kSheet);
  gfx::drawRect(fb, fbWidth, clip, panel, kAccent);
  gfx::drawRect(fb, fbWidth, clip,
                {static_cast<int16_t>(panel.x + 1),
                 static_cast<int16_t>(panel.y + 1),
                 static_cast<int16_t>(panel.w - 2),
                 static_cast<int16_t>(panel.h - 2)},
                kChromeLine);

  const bool load = galleryDialog_ == GalleryDialog::Load;
  gfx::drawText(fb, fbWidth, clip,
                {static_cast<int16_t>(panel.x + 16),
                 static_cast<int16_t>(panel.y + 16)},
                load ? "Open drawing?" : "Delete drawing?", kText, 2);
  drawTextCentered(fb, fbWidth, clip,
                   {static_cast<int16_t>(panel.x + 8),
                    static_cast<int16_t>(panel.y + 54),
                    static_cast<int16_t>(panel.w - 16), 24},
                   galleryNames_[gallerySelected_], kWhite, 2);

  const char* hint = load ? "Open this drawing?" : "This cannot be undone.";
  if (load && documentDirty_) {
    hint = "Unsaved changes will be lost.";
  }
  drawTextCentered(fb, fbWidth, clip,
                   {static_cast<int16_t>(panel.x + 8),
                    static_cast<int16_t>(panel.y + 92),
                    static_cast<int16_t>(panel.w - 16), 24},
                   hint, kTextDim, 2);

  gfx::fillRect(fb, fbWidth, clip, ui_layout::kGalleryCancel, kButton);
  gfx::drawRect(fb, fbWidth, clip, ui_layout::kGalleryCancel, kButtonBorder);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kGalleryCancel, "Cancel", kText,
                   2);

  const Rect action = load ? ui_layout::kGalleryOpen : ui_layout::kGalleryDelete;
  gfx::fillRect(fb, fbWidth, clip, action,
                load ? kButtonActive : rgb565(128, 32, 32));
  gfx::drawRect(fb, fbWidth, clip, action, load ? kAccent : kWhite);
  drawTextCentered(fb, fbWidth, clip, action, load ? "Open" : "Delete", kText, 2);
}

}  // namespace paint
