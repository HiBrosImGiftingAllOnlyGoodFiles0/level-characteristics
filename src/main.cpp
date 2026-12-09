#include <Geode/Geode.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/utils/web.hpp>
#include <matjson.hpp>

using namespace geode::prelude;

// Все 11 характеристик (тег -> имя файла в resources/ без .png)
static const std::vector<std::pair<std::string, std::string>> AVAILABLE_TAGS = {
    {"moderate", "moderate"},
    {"midspeed", "midspeed"},
    {"speed", "speed"},
    {"speed+", "speedplus"},
    {"accelerating", "accelerating"},
    {"asym-duals", "asymduals"},
    {"flow", "flow"},
    {"timings", "timings"},
    {"memory", "memory"},
    {"ship", "ship"},
    {"wave", "wave"}
};

// Попап-окно выбора характеристик (панель для рейта — только для разработчика)
class RateCharacteristicsPopup : public geode::Popup {
protected:
    int m_levelID;
    std::set<std::string> m_selectedTags;
    std::function<void(std::vector<std::string>)> m_onSave;
    async::TaskHolder<web::WebResponse> m_postListener;

    bool init(int levelID, std::vector<std::string> currentTags, std::function<void(std::vector<std::string>)> onSave) {
        if (!Popup::init(380.f, 265.f)) return false;

        m_levelID = levelID;
        m_onSave = onSave;
        for (const auto& t : currentTags) {
            m_selectedTags.insert(t);
        }

        this->setTitle("Level Characteristics (Rate)");

        auto menu = CCMenu::create();
        menu->setPosition(m_mainLayer->getContentSize() / 2);
        m_mainLayer->addChild(menu);

        int col = 0;
        int row = 0;
        for (const auto& [tag, file] : AVAILABLE_TAGS) {
            bool active = m_selectedTags.count(tag) > 0;
            auto label = CCLabelBMFont::create(tag.c_str(), active ? "goldFont.fnt" : "bigFont.fnt");
            label->setScale(0.42f);

            auto btn = CCMenuItemExt::createSpriteExtra(label, [this, tag, label](CCMenuItemSpriteExtra*) {
                if (m_selectedTags.count(tag)) {
                    m_selectedTags.erase(tag);
                    label->setFntFile("bigFont.fnt");
                } else {
                    m_selectedTags.insert(tag);
                    label->setFntFile("goldFont.fnt");
                }
            });

            btn->setPosition(CCPoint(-115.f + col * 115.f, 65.f - row * 32.f));
            menu->addChild(btn);

            col++;
            if (col >= 3) {
                col = 0;
                row++;
            }
        }

        auto saveSpr = ButtonSprite::create("Save", "goldFont.fnt", "GJ_button_01.png", 0.8f);
        auto saveBtn = CCMenuItemExt::createSpriteExtra(saveSpr, [this](CCMenuItemSpriteExtra*) {
            this->sendToServer();
        });
        saveBtn->setPosition(CCPoint(0.f, -95.f));
        menu->addChild(saveBtn);

        return true;
    }

    void sendToServer() {
        auto url = Mod::get()->getSettingValue<std::string>("server-url") + "/rate";
        auto secret = Mod::get()->getSettingValue<std::string>("admin-secret");
        std::vector<std::string> tagsVec(m_selectedTags.begin(), m_selectedTags.end());

        matjson::Value body = matjson::makeObject({
            {"level_id", m_levelID},
            {"tags", tagsVec},
            {"secret", secret}
        });

        auto req = web::WebRequest();
        req.bodyJSON(body);

        m_postListener.spawn(
            req.post(url),
            [this, tagsVec](web::WebResponse res) {
                if (res.ok()) {
                    Notification::create("Характеристики сохранены!", NotificationIcon::Success)->show();
                    if (m_onSave) {
                        m_onSave(tagsVec);
                    }
                    this->onClose(nullptr);
                } else {
                    Notification::create("Ошибка: впиши Secret Key в настройках мода и запусти server.py!", NotificationIcon::Error)->show();
                }
            }
        );
    }

public:
    static RateCharacteristicsPopup* create(int levelID, std::vector<std::string> currentTags, std::function<void(std::vector<std::string>)> onSave) {
        auto ret = new RateCharacteristicsPopup();
        if (ret->init(levelID, currentTags, onSave)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class $modify(MyLevelInfoLayer, LevelInfoLayer) {
    struct Fields {
        CCNode* m_iconsContainer = nullptr;
        std::vector<std::string> m_currentTags;
        async::TaskHolder<web::WebResponse> m_getListener;
    };

    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;

        int levelID = level->m_levelID.value();
        if (levelID <= 0) return true;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        // 1. Контейнер с иконками характеристик (видят ВСЕ игроки слева от лица сложности)
        CCPoint containerPos = CCPoint(winSize.width / 2 - 145.f, winSize.height / 2 + 25.f);
        if (this->m_difficultySprite) {
            containerPos = CCPoint(
                this->m_difficultySprite->getPositionX() - 48.f,
                this->m_difficultySprite->getPositionY()
            );
        }

        m_fields->m_iconsContainer = CCNode::create();
        m_fields->m_iconsContainer->setPosition(containerPos);
        m_fields->m_iconsContainer->setContentSize(CCSize(36.f, 130.f));
        m_fields->m_iconsContainer->setLayout(
            ColumnLayout::create()
                ->setGap(4.f)
                ->setAxisReverse(true)
                ->setAxisAlignment(AxisAlignment::Center)
        );
        this->addChild(m_fields->m_iconsContainer, 10);

        // 2. Кнопка рейта характеристик (появляется ТОЛЬКО у разработчика ItsNothingHeres)
        std::string currentUser = "";
        if (auto accManager = GJAccountManager::sharedState()) {
            currentUser = accManager->m_username;
        }

        if (currentUser == "ItsNothingHeres") {
            auto btnSpr = CircleButtonSprite::createWithSpriteFrameName(
                "GJ_starsIcon_001.png",
                1.f,
                CircleBaseColor::Green,
                CircleBaseSize::Medium
            );
            auto devBtn = CCMenuItemExt::createSpriteExtra(btnSpr, [this, levelID](CCMenuItemSpriteExtra*) {
                RateCharacteristicsPopup::create(levelID, m_fields->m_currentTags, [this](std::vector<std::string> newTags) {
                    m_fields->m_currentTags = newTags;
                    this->updateTagsIcons();
                })->show();
            });

            auto menu = CCMenu::create();
            menu->setPosition(CCPoint(34.f, winSize.height / 2 + 12.f));
            menu->addChild(devBtn);
            this->addChild(menu, 10);
        }

        // 3. Запрос тегов с сервера (для всех игроков)
        auto url = fmt::format("{}/level/{}", Mod::get()->getSettingValue<std::string>("server-url"), levelID);
        auto req = web::WebRequest();

        m_fields->m_getListener.spawn(
            req.get(url),
            [this](web::WebResponse res) {
                if (res.ok()) {
                    auto jsonRes = res.json();
                    if (jsonRes.isOk()) {
                        auto json = jsonRes.unwrap();
                        m_fields->m_currentTags.clear();
                        if (json.contains("tags") && json["tags"].isArray()) {
                            for (const auto& item : json["tags"].asArray().unwrap()) {
                                if (item.isString()) {
                                    m_fields->m_currentTags.push_back(item.asString().unwrap());
                                }
                            }
                        }
                        this->updateTagsIcons();
                    }
                }
            }
        );

        return true;
    }

    void updateTagsIcons() {
        if (!m_fields->m_iconsContainer) return;
        m_fields->m_iconsContainer->removeAllChildren();

        for (const auto& tag : m_fields->m_currentTags) {
            std::string fileName = tag;
            for (const auto& [t, f] : AVAILABLE_TAGS) {
                if (t == tag) {
                    fileName = f;
                    break;
                }
            }

            std::string sprPath = fmt::format("{}/{}.png", Mod::get()->getID(), fileName);
            auto spr = CCSprite::create(sprPath.c_str());

            if (spr) {
                spr->setScale(0.052f);
                m_fields->m_iconsContainer->addChild(spr);
            } else {
                auto fallback = CCLabelBMFont::create(tag.c_str(), "chatFont.fnt");
                fallback->setScale(0.55f);
                m_fields->m_iconsContainer->addChild(fallback);
            }
        }
        m_fields->m_iconsContainer->updateLayout();
    }
};
