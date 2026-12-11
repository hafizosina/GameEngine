// Test 10: drag and drop (UIDragItem / UIDropZone).
#include "UiLabTests.hpp"
#include "ui/widgets/UIDragDrop.hpp"

namespace Zhenzhu {

namespace {

const Color4 kDim = { 154, 163, 178, 255 };

struct ItemDef { const char* label; const char* kind; Color4 color; };
const ItemDef kItems[] = {
    { "Sword",  "weapon", { 196, 72, 72, 255 } },
    { "Bow",    "weapon", { 210, 130, 50, 255 } },
    { "Potion", "potion", { 140, 80, 200, 255 } },
    { "Potion", "potion", { 140, 80, 200, 255 } },
    { "Gem",    "gem",    { 40, 160, 160, 255 } },
    { "Bomb",   "bomb",   { 100, 104, 112, 255 } },
};
constexpr int kBagSlots = 8;

class DragDropTest : public LabTest {
public:
    std::string Name() const override { return "Drag & drop"; }
    std::string Instructions() const override {
        return "Drag items between bag slots. Drop a weapon on WEAPON, potions on the BELT, anything "
               "on the BOARD, and the Bomb in TRASH. Drop the Gem on WEAPON. Drop an item on a full "
               "bag slot. Drag two items at once with two fingers. Reset starts over.";
    }
    std::string Expected() const override {
        return "The item lifts and follows your finger; a faded copy stays in its slot. Slots light "
               "GREEN when the item fits, RED when not. A wrong or empty-space drop slides back. A "
               "full slot swaps the two items. Trash removes it. Two fingers move two items.";
    }

    void Build(UINode& area, LabEnv&) override {
        m_Area = &area;
        m_Weapon = nullptr; m_Belt = nullptr; m_Board = nullptr;

        auto* col = AddColumn(area, 10.f, Align::Stretch);
        col->fitContent = false;
        col->SetStretch(10.f);

        // Bag: 2 × 4 one-item slots.
        AddLabel(*col, "BAG (one item per slot, full slot = swap)", 18, kDim);
        std::vector<UIDropZone*> bag;
        for (int r = 0; r < 2; ++r) {
            auto* row = AddRow(*col, 10.f, Align::Start);
            for (int c = 0; c < kBagSlots / 2; ++c) {
                auto* z = row->Add<UIDropZone>();
                z->name = "bag_" + std::to_string(r * (kBagSlots / 2) + c);
                Watch(z);
                bag.push_back(z);
            }
        }
        for (size_t i = 0; i < std::size(kItems); ++i) {
            auto* it = bag[i]->Add<UIDragItem>(kItems[i].label, kItems[i].kind);
            it->name  = std::string("item_") + kItems[i].label + (i == 3 ? "2" : "");
            it->color = kItems[i].color;
            Watch(it);
        }

        // Equipment row.
        auto* eq = AddRow(*col, 16.f, Align::End);
        auto labeled = [&](const std::string& title, UIDropZone* z) {
            auto* c = AddColumn(*eq, 4.f, Align::Start);
            AddLabel(*c, title, 18, kDim);
            c->AddChild(std::unique_ptr<UINode>(z));
            return z;
        };
        m_Weapon = labeled("WEAPON (weapons only)", new UIDropZone());
        m_Weapon->name    = "slot_weapon";
        m_Weapon->accepts = { "weapon" };
        Watch(m_Weapon);

        m_Belt = labeled("BELT (3 potions)", new UIDropZone());
        m_Belt->name     = "slot_belt";
        m_Belt->accepts  = { "potion" };
        m_Belt->capacity = 3;
        m_Belt->size     = { 290.f, 96.f };
        m_Belt->layout.justify = Justify::Start;
        Watch(m_Belt);

        auto* trash = labeled("TRASH", new UIDropZone());
        trash->name            = "slot_trash";
        trash->deleteItem      = true;
        trash->backgroundColor = { 120, 40, 40, 120 };
        trash->onDrop = [this](UIDragItem&, UIDropZone*) { ++m_Trashed; };
        auto* x = AddLabel(*trash, "X", 30, { 255, 255, 255, 90 });
        x->ignoreLayout = true;
        x->SetAnchors({ 0.5f, 0.5f });

        auto* reset = AddButton(*eq, "Reset", { 130.f, 60.f });
        reset->onClick = [this] {
            UINode* a = m_Area;
            a->RemoveAllChildren();
            m_Drags = m_Drops = m_Returns = m_Swaps = m_Trashed = m_Active = m_MaxActive = 0;
            Build(*a, *m_Env);
        };

        // Free board.
        AddLabel(*col, "BOARD (any number, any item)", 18, kDim);
        m_Board = col->Add<UIDropZone>();
        m_Board->name     = "slot_board";
        m_Board->capacity = 0;
        m_Board->grow     = 1.f;
        m_Board->size     = { 0.f, 100.f };
        m_Board->layout.justify = Justify::Start;
        m_Board->layout.wrap    = true;
        Watch(m_Board);
    }

    void Update(float, LabEnv& env) override { m_Env = &env; }

    StatList Stats() const override {
        auto content = [](const UIDropZone* z) {
            if (!z) return std::string("?");
            std::string s;
            for (const auto& c : z->Children())
                if (auto* i = dynamic_cast<const UIDragItem*>(c.get())) s += (s.empty() ? "" : ", ") + i->label;
            return s.empty() ? std::string("empty") : s;
        };
        return {
            { "drags started", std::to_string(m_Drags) },
            { "drops accepted", std::to_string(m_Drops) },
            { "returned", std::to_string(m_Returns) },
            { "swaps", std::to_string(m_Swaps) },
            { "trashed", std::to_string(m_Trashed) },
            { "max at once", std::to_string(m_MaxActive) },
            { "weapon slot", content(m_Weapon) },
            { "belt", m_Belt ? std::to_string(m_Belt->ItemCount()) : "?" },
            { "board", content(m_Board) },
        };
    }

private:
    void Watch(UIDragItem* it) {
        it->onDragStart = [this] { ++m_Drags; m_MaxActive = std::max(m_MaxActive, ++m_Active); };
        it->onDragEnd   = [this](UIDropZone* z) { --m_Active; if (z) ++m_Drops; else ++m_Returns; };
    }
    void Watch(UIDropZone* z) {
        z->onDrop = [this, z](UIDragItem& item, UIDropZone* from) {
            if (z->capacity == 1 && from != z && z->ItemCount() >= 1 && item.Parent() != z) ++m_Swaps;
        };
    }

    UINode*     m_Area   = nullptr;
    LabEnv*     m_Env    = nullptr;
    UIDropZone* m_Weapon = nullptr;
    UIDropZone* m_Belt   = nullptr;
    UIDropZone* m_Board  = nullptr;
    int m_Drags = 0, m_Drops = 0, m_Returns = 0, m_Swaps = 0, m_Trashed = 0;
    int m_Active = 0, m_MaxActive = 0;
};

} // namespace

std::unique_ptr<LabTest> MakeDragDropTest() { return std::make_unique<DragDropTest>(); }

} // namespace Zhenzhu
