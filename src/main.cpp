#include <Geode/Geode.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <map>
#include <sstream>

using namespace ジオード::前奏曲；

static bool s_viewing = false;

// 閲覧専用レイヤー。ドラッグでスクロール、ボタンでズーム
class ViewerLayer : public CCLayer {
    LevelEditorLayer* m_editor = nullptr;
    Ref<GJGameLevel> m_level;
    decltype(GJGameLevel::m_levelString) m_oldString;
    float m_zoom = 1.f;
    bool m_placed = false;

    bool setup(LevelEditorLayer* エディタ、 GJGameLevel* レベル、 デクリタイプ(GJGameLevel::m_levelString) 古い) {
        if (!CCLayer::init()) return false;
        m_editor = エディタ；
        m_level = レベル；
        m_oldString = 古い；

        auto 勝利 = CCDirector::get()ー>getWinSize();
        auto メニュー = CCMenu::create();
        メニュー->setPosition({0, 0});
        thisー>addChild(メニュー);

        auto 追加 = [&](char const* テキスト、 float x、 auto コールバック) {
            auto spr = ButtonSprite::create(テキスト);
            spr->setScale(.6f);
            auto btn = CCMenuItemExt::createSpriteExtra(spr、コールバック);
            btn->setPosition({x、勝ちます。height - 25});
            メニュー->addChild(btn);
        };
        // GDのフォントは日本語を表示できないので英語にする
        add("Back", 45, [this](auto) { thisー>close(); });
        add("Stats", 勝つ。width / 2, [this](auto) {
            if (auto ポップアップ = DeathTrackerPopup::create(m_レベル)) ポップアップ->見せる();
        });
        add("-", 勝つ。width - 75, [this](auto) { thisー>zoom(.8f); });
        add("+", 勝つ。width - 30, [this](auto) { thisー>zoom(1.25f); });

        // メニュー(-128)より後、EditorUI(0)より先にタッチを受け取る
        thisー>setTouchMode(kCCTouchesOneByOne);
        thisー>setTouchPriority(-1);
        thisー>setTouchEnabled(true);
        this->scheduleUpdate();
        this->drawMarkers();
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
            if (auto skull = CCSprite::createWithSpriteFrameName("miniSkull_001.png")) {
                skull->setPosition(pos);
                m_editor->m_objectLayer->addChild(skull, 10000);
            }
            auto text = fmt::format("x{} {}%", values[i + 2], values[i + 3]);
            auto label = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
            label->setScale(.3f);
            label->setPosition(pos + CCPoint{0, 16});
            m_editor->m_objectLayer->addChild(label, 10001);
        }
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
静的 空所 トップライトを見つける(CCNode* ノード、 CCSize 勝つ、 CCPoint& 最高) {
    もし (!ノード->見える()) 戻る;
    もし (タイプ情報_キャスト<CCMenuItem*>(ノード) && ノード->getParent()) {
        自動 p = ノード->親を取得する()ー>ワールドスペースに変換する(ノード->getPosition());
        もし (p。x > 勝つ。幅 - 70 && p。x < 勝つ。width && p。y > 勝つ。height * .6f && p。y < 最高。y) ベスト = p;
    }
    のために (自動 子: CCArrayExt<CCNode*>(ノード->getChildren())) findTopRight(子供、勝つ、最高);
}

// 公式ゆうジ: 右上死亡身追跡〜ゆうき一
クラス $修正する(MySelect、LevelSelectLayer) {
    ブール 初期(int ページ) {
        むし (!たんわんわんわんわんわ(・ペジ)) return false;
        // 他・・・・・
        けんしょ>ぎょしゃく一座(ぎゅうぎゅうぎゅう_・レ・レ・レ・(MySelect::addViewButton), 0.f);
        戻る 真実;
    }
    空所 空所 空所 空所(アンテ・エ・) {
        自動 勝利 = CCDirector::得る()・>みかんむむむくくこくこくこくこく();
        CCPoint = {勝つ。幅 - 30, 勝つ。高さ};
        よぉ〜〜〜〜〜(ポス、勝つ、pos);
        自動 btn = 自動 btn([にゃん] {
            int 合計 = m_scrollLayer->合計ペー悸数を可得();
            むし (合計 <= 0) 我々；
            int id = (m_scrollLayer->m_・ペジ % 合計 + 合計) % 合計 + 1;
            むし (id > 22) 我々；
            たんむしゃむしゃ::たんむしゃ(ガツガツガツガツガツ::get()・>getMainLevel(ID、偽));
        });
        むし (!btn) 我々；
        自動 = CCMenu::CCMenu(btn);
        バカ->バカガカガカ({・ス。x、ツ。y >= 勝ちま。身長？勝つ。高さ - 70 : ・ス。y - 40});
        ド・ド・->ド・ドID(「ひょーひょーひょー」_spr);
        けんしょ>子を追加(バカ、 10);
    }
};

// 閲覧一個自動保存・・・・・
$修正さん(たんむしんむしん) {
    空所 自動保存ゆうちょう(アンテ・エ・ dt) { むし (!s_閲覧) マンガァンガァン::checkAutoSave(dt); }
    空所 自動保存() { むし (!s_閲覧) マンガァンガァン::doAutoSave(); }
    空所 自動烐クアプを実行みちょう() { むし (!s_閲覧) マンガァンガァン::doAutoBackup(); }
};
$修正さん(むっつりUI) {
    空所 ガンガン(CCObject* 這信者) { むし (!s_閲覧) オンパウスUI::onPause(送信者); }
};
