#include <Geode/Geode.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <map>
#include <sstream>

using namespace geode::prelude;

static bool s_viewing = false;

// 閲覧専用レイヤー。ドラッグでスクロール、ボタンでズーム
class ViewerLayer : public CCLayer {
    LevelEditorLayer* m_editor = nullptr;
    Ref<GJGameLevel> m_level;
    decltype(GJGameLevel::m_levelString) m_oldString;
    float m_zoom = 1.f;
    bool m_placed = false;
    Slider* m_slider = nullptr;
    float m_length = 1000.f;

    bool setup(LevelEditorLayer* editor, GJGameLevel* level, decltype(GJGameLevel::m_levelString) old) {
        if (!CCLayer::init()) return false;
        m_editor = editor;
        m_level = level;
        m_oldString = old;

        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        this->addChild(menu);

        auto add = [&](char const* text, float x, auto callback) {
            auto spr = ButtonSprite::create(text);
            spr->setScale(.6f);
            auto btn = CCMenuItemExt::createSpriteExtra(spr, callback);
            btn->setPosition({x, win.height - 25});
            menu->addChild(btn);
        };
        // GDのフォントは日本語を表示できないので英語にする
        add("Back", 45, [this](auto) { this->close(); });
        add("Stats", win.width / 2, [this](auto) {
            if (auto popup = DeathTrackerPopup::create(m_level)) popup->show();
        });
        add("-", win.width - 75, [this](auto) { this->zoom(.8f); });
        add("+", win.width - 30, [this](auto) { this->zoom(1.25f); });

        // メニュー(-128)より後、EditorUI(0)より先にタッチを受け取る
        this->setTouchMode(kCCTouchesOneByOne);
        this->setTouchPriority(-1);
        this->setTouchEnabled(true);
        this->scheduleUpdate();
        this->drawMarkers();

        for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
            m_length = std::max(m_length, obj->getPositionX());
        }
        m_slider = Slider::create(this, menu_selector(ViewerLayer::onSlider), 1.f);
        m_slider->setPosition({win.width / 2, 22});
        this->addChild(m_slider);
        return true;
    }

    // m_deathMarkers は「横マス,縦マス,回数,%」の繰り返し。1マスは10
    void drawMarkers() {
        std::string data(m_level->m_deathMarkers.data(), m_level->m_deathMarkers.size());
        std::stringstream stream(data);
        std::string part;
        std::vector<int> values;
        while (std::getline(stream, part, ',')) {
            values.push_back(geode::utils::numFromString<int>(part).unwrapOr(0));
        }
        for (size_t i = 0; i + 3 < values.size(); i += 4) {
            CCPoint pos = {values[i] * 10.f + 5.f, values[i + 1] * 10.f + 5.f};
            int count = values[i + 2];
            auto marker = CCNode::create();
            marker->setPosition(pos);
            // 回数の分だけピンを並べる(最大3本)
            int pins = std::clamp(count, 1, 3);
            for (int n = 0; n < pins; n++) {
                auto pin = makePin();
                pin->setPosition({(n - (pins - 1) / 2.f) * 8.f, 0.f});
                marker->addChild(pin);
            }
            if (count > 1) {
                auto box = makeBox(count);
                box->setPosition({0.f, 27.f});
                marker->addChild(box);
            }
            m_editor->m_objectLayer->addChild(marker, 10000);
        }
    }

    // 白いしずく型に青い×。先端が死亡位置
    static CCDrawNode* makePin() {
        auto node = CCDrawNode::create();
        ccColor4F white = {1.f, 1.f, 1.f, 1.f};
        ccColor4F black = {0.f, 0.f, 0.f, 1.f};
        ccColor4F blue = {.1f, .7f, .95f, 1.f};
        CCPoint center = {0.f, 9.f};
        CCPoint outer[] = {{-7.f, 5.f}, {0.f, -2.f}, {7.f, 5.f}};
        CCPoint inner[] = {{-6.f, 6.f}, {0.f, 0.f}, {6.f, 6.f}};
        node->drawPolygon(outer, 3, black, 0.f, black);
        node->drawDot(center, 9.f, black);
        node->drawPolygon(inner, 3, white, 0.f, white);
        node->drawDot(center, 7.8f, white);
        node->drawSegment({-3.f, 6.f}, {3.f, 12.f}, 1.4f, blue);
        node->drawSegment({-3.f, 12.f}, {3.f, 6.f}, 1.4f, blue);
        return node;
    }

    // 回数を表示する水色の四角
    static CCNode* makeBox(int count) {
        auto node = CCNode::create();
        auto shape = CCDrawNode::create();
        auto square = [shape](float w, float h, ccColor4F color) {
            CCPoint points[] = {{-w, -h}, {w, -h}, {w, h}, {-w, h}};
            shape->drawPolygon(points, 4, color, 0.f, color);
        };
        float width = count >= 10 ? 13.f : 10.f;
        square(width + 1.5f, 11.5f, {0.f, 0.f, 0.f, 1.f});
        square(width, 10.f, {.45f, .85f, 1.f, 1.f});
        square(width - 2.5f, 7.5f, {.1f, .55f, .7f, 1.f});
        node->addChild(shape);
        auto label = CCLabelBMFont::create(fmt::format("{}", count).c_str(), "bigFont.fnt");
        label->setScale(.4f);
        label->setPosition({0.f, 1.f});
        node->addChild(label);
        return node;
    }

    void onSlider(CCObject* sender) {
        float value = static_cast<SliderThumb*>(sender)->getValue();
        auto layer = m_editor->m_objectLayer;
        float half = CCDirector::get()->getWinSize().width / 2;
        layer->setPositionX(half - value * m_length * layer->getScale());
    }

    // スタート付近で一番オブジェクトが多い高さ
    float startHeight() {
        std::map<int, int> rows;
        for (auto obj : CCArrayExt<GameObject*>(m_editor->m_objects)) {
            if (obj->getPositionX() > 1500 || obj->m_objectType == GameObjectType::Modifier) continue;
            rows[static_cast<int>(obj->getPositionY() / 90)]++;
        }
        float y = m_editor->m_player1->getPositionY();
        int best = 0;
        for (auto const& [row, count] : rows) {
            if (count > best) {
                best = count;
                y = row * 90 + 45.f;
            }
        }
        return y;
    }

    // エディタ側が再表示するので、毎フレーム隠して大きさも0にする
    void update(float) override {
        m_editor->m_editorUI->setVisible(false);
        m_editor->m_editorUI->setScale(0.f);
        for (auto node : CCArrayExt<CCNode*>(this->getParent()->getChildren())) {
            if (node != m_editor && node != this && !typeinfo_cast<FLAlertLayer*>(node)) {
                node->setVisible(false);
            }
        }
        if (!m_placed) {
            m_placed = true;
            auto win = CCDirector::get()->getWinSize();
            float scale = m_editor->m_objectLayer->getScale();
            m_editor->m_objectLayer->setPosition({win.width * .2f, win.height * .5f - this->startHeight() * scale});
        }
        // ドラッグやズームに合わせてスライダーも動かす
        auto layer = m_editor->m_objectLayer;
        float half = CCDirector::get()->getWinSize().width / 2;
        float center = (half - layer->getPositionX()) / layer->getScale();
        m_slider->setValue(std::clamp(center / m_length, 0.f, 1.f));
    }

    void registerWithTouchDispatcher() override {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -1, true);
    }
    bool ccTouchBegan(CCTouch*, CCEvent*) override { return true; }
    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        auto layer = m_editor->m_objectLayer;
        layer->setPosition(layer->getPosition() + touch->getDelta());
    }

    void zoom(float factor) {
        m_zoom = std::clamp(m_zoom * factor, .2f, 3.f);
        m_editor->m_editorUI->updateZoom(m_zoom);
    }

    void close() {
        m_level->m_levelString = m_oldString;
        s_viewing = false;
        FMODAudioEngine::sharedEngine()->stopAllMusic(true);
        CCDirector::get()->popScene();
        GameManager::get()->fadeInMenuMusic();
    }

public:
    static void open(GJGameLevel* level) {
        if (!level || s_viewing) return;
        auto old = level->m_levelString;
        if (level->m_levelType == GJLevelType::Main) {
            level->m_levelString = LocalLevelManager::get()->getMainLevelString(level->m_levelID.value());
        }
        if (level->m_levelString.empty()) {
            FLAlertLayer::create("Death Viewer", "先にステージをダウンロードしてください。", "OK")->show();
            return;
        }
        s_viewing = true;
        auto scene = LevelEditorLayer::scene(level, false);
        auto editor = scene->getChildByType<LevelEditorLayer>(0);
        if (!editor) {
            level->m_levelString = old;
            s_viewing = false;
            return;
        }
        editor->m_editorUI->setVisible(false);

        auto layer = new ViewerLayer();
        if (layer->setup(editor, level, old)) {
            layer->autorelease();
            layer->setID("viewer"_spr);
            scene->addChild(layer, 100);
        } else delete layer;
        CCDirector::get()->pushScene(scene);
    }
};

static CCMenuItemSpriteExtra* makeButton(std::function<void()> action) {
    auto spr = ButtonSprite::create("MAP", "goldFont.fnt", "GJ_button_02.png", .8f);
    if (!spr) return nullptr;
    spr->setScale(.6f);
    auto btn = CCMenuItemExt::createSpriteExtra(spr, [action](auto) { action(); });
    btn->setID("view-deaths"_spr);
    return btn;
}

// オンラインステージ: 左上(戻るボタンの右)
class $modify(LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        auto btn = makeButton([this] { ViewerLayer::open(m_level); });
        if (!btn) return true;
        auto menu = CCMenu::createWithItem(btn);
        menu->setPosition({70, CCDirector::get()->getWinSize().height - 25});
        menu->setID("view-deaths-menu"_spr);
        this->addChild(menu, 10);
        return true;
    }
};

// 右上にある既存ボタンのうち、一番下の位置を探す
static void findTopRight(CCNode* node, CCSize win, CCPoint& best) {
    if (!node->isVisible()) return;
    if (typeinfo_cast<CCMenuItem*>(node) && node->getParent()) {
        auto p = node->getParent()->convertToWorldSpace(node->getPosition());
        if (p.x > win.width - 70 && p.x < win.width && p.y > win.height * .6f && p.y < best.y) best = p;
    }
    for (auto child : CCArrayExt<CCNode*>(node->getChildren())) findTopRight(child, win, best);
}

// 公式ステージ: 右上の死亡追跡ボタンの下
class $modify(MySelect, LevelSelectLayer) {
    bool init(int page) {
        if (!LevelSelectLayer::init(page)) return false;
        // 他のmodがボタンを追加し終えてから配置する
        this->scheduleOnce(schedule_selector(MySelect::addViewButton), 0.f);
        return true;
    }
    void addViewButton(float) {
        auto win = CCDirector::get()->getWinSize();
        CCPoint pos = {win.width - 30, win.height};
        findTopRight(this, win, pos);
        auto btn = makeButton([this] {
            int total = m_scrollLayer->getTotalPages();
            if (total <= 0) return;
            int id = (m_scrollLayer->m_page % total + total) % total + 1;
            if (id > 22) return;
            ViewerLayer::open(GameLevelManager::get()->getMainLevel(id, false));
        });
        if (!btn) return;
        auto menu = CCMenu::createWithItem(btn);
        menu->setPosition({pos.x, pos.y >= win.height ? win.height - 70 : pos.y - 40});
        menu->setID("view-deaths-menu"_spr);
        this->addChild(menu, 10);
    }
};

// 閲覧中は自動保存・バックアップ・ポーズを止める
class $modify(LevelEditorLayer) {
    void checkAutoSave(float dt) { if (!s_viewing) LevelEditorLayer::checkAutoSave(dt); }
    void doAutoSave() { if (!s_viewing) LevelEditorLayer::doAutoSave(); }
    void doAutoBackup() { if (!s_viewing) LevelEditorLayer::doAutoBackup(); }
};
class $modify(EditorUI) {
    void onPause(CCObject* sender) { if (!s_viewing) EditorUI::onPause(sender); }
};
