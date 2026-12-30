#include <Geode/Geode.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

static bool s_viewing = false;

// 閲覧専用レイヤー。ドラッグでスクロール、ボタンでズーム
class ViewerLayer : public CCLayer {
    LevelEditorLayer* m_editor = nullptr;
    Ref<GJGameLevel> m_level;
    decltype(GJGameLevel::m_levelString) m_oldString;
    float m_zoom = 1.f;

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
        add("Stats", win.width / 2 - 60, [this](auto) {
            if (auto popup = DeathTrackerPopup::create(m_level)) popup->show();
        });
        add("Copy Data", win.width / 2 + 60, [this](auto) { this->copyData(); });
        add("-", win.width - 75, [this](auto) { this->zoom(.8f); });
        add("+", win.width - 30, [this](auto) { this->zoom(1.25f); });

        // メニュー(-128)より後、EditorUI(0)より先にタッチを受け取る
        this->setTouchMode(kCCTouchesOneByOne);
        this->setTouchPriority(-1);
        this->setTouchEnabled(true);
        this->scheduleUpdate();
        return true;
    }

    // エディタ側が再表示するので、毎フレーム隠す
    void update(float) override {
        m_editor->m_editorUI->setVisible(false);
    }

    // デスマーカーの保存形式を調べるため、生データを16進数でコピー
    static std::string toHex(std::string const& text) {
        std::string out = fmt::format("size={} ", text.size());
        for (size_t i = 0; i < text.size() && i < 2000; i++) {
            out += fmt::format("{:02x}", static_cast<unsigned char>(text[i]));
        }
        return out;
    }
    void copyData() {
        auto toStd = [](auto const& v) { return std::string(v.data(), v.size()); };
        int id = m_level->m_levelID.value();
        std::string global;
        auto& cache = GameLevelManager::get()->m_deathDataBlobCache;
        if (auto it = cache.find(id); it != cache.end()) global = toStd(it->second);

        auto report = fmt::format(
            "level={}\nlocal={}\nlevelBlob={}\ncache={}\npercent={}",
            id,
            toHex(toStd(m_level->m_deathMarkers)),
            toHex(toStd(m_level->m_deathDataBlob)),
            toHex(global),
            toHex(toStd(m_level->m_deathsPerPercent))
        );
        geode::utils::clipboard::write(report);
        FLAlertLayer::create("Death Viewer", "Copied!", "OK")->show();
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
    auto spr = CircleButtonSprite::createWithSpriteFrameName("miniSkull_001.png");
    if (!spr) return nullptr;
    spr->setScale(.65f);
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
