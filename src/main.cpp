#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace {
    bool isInteractable(GameObjectType type) {
        switch (type) {
            case GameObjectType::InverseGravityPortal:
            case GameObjectType::NormalGravityPortal:
            case GameObjectType::ShipPortal:
            case GameObjectType::CubePortal:
            case GameObjectType::YellowJumpPad:
            case GameObjectType::PinkJumpPad:
            case GameObjectType::GravityPad:
            case GameObjectType::YellowJumpRing:
            case GameObjectType::PinkJumpRing:
            case GameObjectType::GravityRing:
            case GameObjectType::InverseMirrorPortal:
            case GameObjectType::NormalMirrorPortal:
            case GameObjectType::BallPortal:
            case GameObjectType::RegularSizePortal:
            case GameObjectType::MiniSizePortal:
            case GameObjectType::UfoPortal:
            case GameObjectType::Modifier:
            case GameObjectType::DualPortal:
            case GameObjectType::SoloPortal:
            case GameObjectType::WavePortal:
            case GameObjectType::RobotPortal:
            case GameObjectType::TeleportPortal:
            case GameObjectType::GreenRing:
            case GameObjectType::DropRing:
            case GameObjectType::SpiderPortal:
            case GameObjectType::RedJumpPad:
            case GameObjectType::RedJumpRing:
            case GameObjectType::CustomRing:
            case GameObjectType::DashRing:
            case GameObjectType::GravityDashRing:
            case GameObjectType::SwingPortal:
            case GameObjectType::GravityTogglePortal:
            case GameObjectType::SpiderOrb:
            case GameObjectType::SpiderPad:
            case GameObjectType::TeleportOrb:
            case GameObjectType::UserCoin:
            case GameObjectType::Collectible:
            case GameObjectType::SecretCoin:
                return true;
            default:
                return false;
        }
    }

    int extrapolationSteps(float dt, double tps) {
        if (dt <= 0.f) return 1;
        int steps = static_cast<int>(std::ceil(tps * static_cast<double>(dt)));
        return std::clamp(steps, 1, 64);
    }

    double getTargetTps() {
        double tps = static_cast<double>(Mod::get()->getSettingValue<int64_t>("extrapolation-tps"));
        return std::max(tps, 240.0);
    }
}

class $modify(NLBaseGameLayer, GJBaseGameLayer) {
    struct Fields {
        CCDrawNode* hitboxNode = nullptr;
    };

    bool init() {
        if (!GJBaseGameLayer::init()) return false;

        auto node = CCDrawNode::create();
        if (node) {
            node->setID("nocliplab-hitbox-node"_spr);
            node->setZOrder(2);
            this->addChild(node);
            m_fields->hitboxNode = node;
        }
        return true;
    }

    double getModifiedDelta(float dt) {
        bool enabled = Mod::get()->getSettingValue<bool>("frame-extrapolation");
        if (!enabled || m_isEditor || !m_started) {
            return GJBaseGameLayer::getModifiedDelta(dt);
        }

        double tps = getTargetTps();
        int steps = extrapolationSteps(dt, tps);

        double extraDelta = 0.0;
        if (m_resumeTimer < 1) {
            extraDelta = static_cast<double>(dt) / static_cast<double>(steps) + m_extraDelta;
        } else {
            m_resumeTimer -= 1;
            extraDelta = m_extraDelta;
        }

        double timeWarp = std::min<float>(m_gameState.m_timeWarp, 1.0f);
        double tickDelta = (1.0 / tps) * timeWarp;
        if (tickDelta <= 0.0) {
            return GJBaseGameLayer::getModifiedDelta(dt);
        }

        double ret = tickDelta * static_cast<double>(static_cast<int>(extraDelta / tickDelta));
        m_extraDelta = extraDelta - ret;
        return ret;
    }

    void update(float dt) {
        bool enabled = Mod::get()->getSettingValue<bool>("frame-extrapolation");
        auto play = PlayLayer::get();

        if (enabled && play && !m_isEditor && m_started && !m_playerDied &&
            !m_levelEndAnimationStarted && dt > 0.f) {
            int steps = extrapolationSteps(dt, getTargetTps());
            for (int i = 0; i < steps; ++i) {
                GJBaseGameLayer::update(dt);
                if (m_playerDied || m_levelEndAnimationStarted) break;
            }
        } else {
            GJBaseGameLayer::update(dt);
        }

        redrawHitboxes();
    }

    void redrawHitboxes() {
        auto node = m_fields->hitboxNode;
        if (!node) return;

        node->clear();

        if (!Mod::get()->getSettingValue<bool>("hitboxes")) return;
        if (m_isEditor) return;

        bool fill = Mod::get()->getSettingValue<bool>("hitbox-fill");
        float fillAlpha = fill ? 0.25f : 0.0f;
        const float thickness = 0.5f;

        ccColor4F hazardBorder = ccc4f(1.f, 0.2f, 0.2f, 1.f);
        ccColor4F hazardFill = ccc4f(1.f, 0.2f, 0.2f, fillAlpha);
        ccColor4F solidBorder = ccc4f(0.2f, 0.6f, 1.f, 1.f);
        ccColor4F solidFill = ccc4f(0.2f, 0.6f, 1.f, fillAlpha);
        ccColor4F passableBorder = ccc4f(1.f, 0.9f, 0.2f, 1.f);
        ccColor4F passableFill = ccc4f(1.f, 0.9f, 0.2f, fillAlpha);
        ccColor4F interactBorder = ccc4f(0.2f, 1.f, 0.4f, 1.f);
        ccColor4F interactFill = ccc4f(0.2f, 1.f, 0.4f, fillAlpha);

        int sectionCount = static_cast<int>(m_sections.size());
        int sizeCount = static_cast<int>(m_sectionSizes.size());

        for (int i = std::max(0, m_leftSectionIndex); i <= m_rightSectionIndex && i < sectionCount; ++i) {
            auto leftSection = m_sections[i];
            if (!leftSection) continue;
            if (i >= sizeCount || !m_sectionSizes[i]) continue;

            int leftSize = static_cast<int>(leftSection->size());
            for (int j = std::max(0, m_bottomSectionIndex); j <= m_topSectionIndex && j < leftSize; ++j) {
                auto section = leftSection->at(j);
                if (!section) continue;

                int sectionSize = m_sectionSizes[i]->at(j);
                for (int k = 0; k < sectionSize; ++k) {
                    auto obj = section->at(k);
                    if (!obj) continue;
                    if (obj == m_player1CollisionBlock || obj == m_player2CollisionBlock) continue;
                    if (obj == m_anticheatSpike) continue;
                    if (obj->m_isDecoration || obj->m_isDecoration2 || obj->m_isInvisible) continue;

                    ccColor4F border, fillColor;
                    bool shouldDraw = true;
                    auto type = obj->m_objectType;

                    if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) {
                        border = hazardBorder;
                        fillColor = hazardFill;
                    } else if (type == GameObjectType::Solid || type == GameObjectType::Slope) {
                        border = solidBorder;
                        fillColor = solidFill;
                    } else if (type == GameObjectType::Breakable || obj->m_isPassable) {
                        border = passableBorder;
                        fillColor = passableFill;
                    } else if (isInteractable(type)) {
                        border = interactBorder;
                        fillColor = interactFill;
                    } else {
                        shouldDraw = false;
                    }

                    if (!shouldDraw) continue;

                    CCRect rect = obj->getObjectRect();
                    if (rect.size.width <= 0.f || rect.size.height <= 0.f) continue;
                    node->drawRect(rect, fillColor, thickness, border, BorderAlignment::Inside);
                }
            }
        }

        auto drawPlayer = [&](PlayerObject* player) {
            if (!player) return;
            CCRect rect = player->getObjectRect(player->m_vehicleSize, player->m_vehicleSize);
            node->drawRect(rect, ccc4f(1.f, 1.f, 1.f, fillAlpha), thickness,
                ccc4f(1.f, 1.f, 1.f, 1.f), BorderAlignment::Inside);
            CCRect inner = player->getObjectRect(0.3f, 0.3f);
            node->drawRect(inner, ccc4f(0.f, 1.f, 0.f, fillAlpha), thickness,
                ccc4f(0.f, 1.f, 0.f, 1.f), BorderAlignment::Inside);
        };

        drawPlayer(m_player1);
        if (m_player2 && m_player2->isRunning()) {
            drawPlayer(m_player2);
        }
    }
};

class $modify(NLPlayLayer, PlayLayer) {
    struct Fields {
        int ticksDead = 0;
        int deaths = 0;
        int timeInLevel = 0;
        bool hasDiedThisTick = false;
        bool didDieLastTick = false;
        bool hasDiedThisAttempt = false;

        float attemptStartPercent = 0.f;
        float bestRunFrom = 0.f;
        float bestRunTo = 0.f;
        float bestRunLength = -1.f;
        bool hasBestRun = false;
        bool runRecorded = false;

        CCLayerColor* tintOverlay = nullptr;
        CCLabelBMFont* statsLabel = nullptr;
        CCLabelBMFont* bestRunLabel = nullptr;
        CCMenuItemSpriteExtra* noclipButton = nullptr;
        ButtonSprite* noclipButtonSprite = nullptr;

        CCMenuItemSpriteExtra* spPrevBtn = nullptr;
        CCMenuItemSpriteExtra* spNextBtn = nullptr;
        CCLabelBMFont* spLabel = nullptr;
    };

    int startPosCount() const {
        return m_startPosObjects ? static_cast<int>(m_startPosObjects->count()) : 0;
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        auto f = m_fields.self();
        auto winSize = CCDirector::get()->getWinSize();

        f->tintOverlay = CCLayerColor::create(ccc4(255, 0, 0, 0));
        if (f->tintOverlay) {
            f->tintOverlay->setID("nocliplab-tint"_spr);
            f->tintOverlay->setZOrder(2);
            if (m_uiLayer) {
                this->insertBefore(f->tintOverlay, m_uiLayer);
            } else {
                this->addChild(f->tintOverlay, 2);
            }
        }

        if (m_uiLayer) {
            auto menu = CCMenu::create();
            menu->setID("nocliplab-menu"_spr);
            menu->setPosition(ccp(0.f, 0.f));

            auto noclipSpr = ButtonSprite::create("NC", "bigFont.fnt", "GJ_button_01.png", 0.6f);
            auto noclipBtn = CCMenuItemSpriteExtra::create(
                noclipSpr, this, menu_selector(NLPlayLayer::onToggleNoclip)
            );
            noclipBtn->setID("nocliplab-noclip-button"_spr);
            noclipBtn->setPosition(ccp(winSize.width - 30.f, winSize.height - 30.f));
            menu->addChild(noclipBtn);

            auto resetSpr = ButtonSprite::create("R", "bigFont.fnt", "GJ_button_01.png", 0.6f);
            auto resetBtn = CCMenuItemSpriteExtra::create(
                resetSpr, this, menu_selector(NLPlayLayer::onResetStats)
            );
            resetBtn->setID("nocliplab-reset-button"_spr);
            resetBtn->setPosition(ccp(winSize.width - 30.f, winSize.height - 70.f));
            menu->addChild(resetBtn);

            m_uiLayer->addChild(menu, 100);

            f->noclipButton = noclipBtn;
            f->noclipButtonSprite = noclipSpr;

            auto label = CCLabelBMFont::create("", "chatFont.fnt");
            label->setID("nocliplab-stats-label"_spr);
            label->setAnchorPoint(ccp(0.f, 1.f));
            label->setPosition(ccp(10.f, winSize.height - 10.f));
            label->setScale(0.75f);
            m_uiLayer->addChild(label, 100);
            f->statsLabel = label;

            auto bestLabel = CCLabelBMFont::create("", "chatFont.fnt");
            bestLabel->setID("nocliplab-best-run-label"_spr);
            bestLabel->setAnchorPoint(ccp(0.f, 1.f));
            bestLabel->setPosition(ccp(10.f, winSize.height - 32.f));
            bestLabel->setScale(0.65f);
            m_uiLayer->addChild(bestLabel, 100);
            f->bestRunLabel = bestLabel;

            auto spPrevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_02_001.png");
            if (spPrevSpr) {
                spPrevSpr->setScale(0.7f);
                auto spPrev = CCMenuItemSpriteExtra::create(
                    spPrevSpr, this, menu_selector(NLPlayLayer::onStartPosPrev)
                );
                spPrev->setID("nocliplab-startpos-prev"_spr);
                spPrev->setPosition(ccp(winSize.width - 70.f, 40.f));
                menu->addChild(spPrev);
                f->spPrevBtn = spPrev;
            }

            auto spNextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_02_001.png");
            if (spNextSpr) {
                spNextSpr->setScale(0.7f);
                spNextSpr->setFlipX(true);
                auto spNext = CCMenuItemSpriteExtra::create(
                    spNextSpr, this, menu_selector(NLPlayLayer::onStartPosNext)
                );
                spNext->setID("nocliplab-startpos-next"_spr);
                spNext->setPosition(ccp(winSize.width - 28.f, 40.f));
                menu->addChild(spNext);
                f->spNextBtn = spNext;
            }

            auto spLabel = CCLabelBMFont::create("", "chatFont.fnt");
            spLabel->setID("nocliplab-startpos-label"_spr);
            spLabel->setAnchorPoint(ccp(0.5f, 0.5f));
            spLabel->setPosition(ccp(winSize.width - 49.f, 66.f));
            spLabel->setScale(0.55f);
            menu->addChild(spLabel);
            f->spLabel = spLabel;
        }

        f->attemptStartPercent = 0.f;
        updateStatsLabel();
        return true;
    }

    void recordRun(float toPercent) {
        auto f = m_fields.self();
        if (f->runRecorded) return;
        f->runRecorded = true;

        float from = std::clamp(f->attemptStartPercent, 0.f, 100.f);
        float to = std::clamp(toPercent, from, 100.f);
        float length = to - from;
        if (!f->hasBestRun || length > f->bestRunLength) {
            f->hasBestRun = true;
            f->bestRunLength = length;
            f->bestRunFrom = from;
            f->bestRunTo = to;
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto f = m_fields.self();
        if (object != m_anticheatSpike) {
            recordRun(getCurrentPercent());
        }
        bool noclip = Mod::get()->getSettingValue<bool>("noclip");

        if (noclip && player && object != m_anticheatSpike && !m_levelEndAnimationStarted) {
            bool isP1 = (player == m_player1);
            bool playerEnabled = isP1
                ? Mod::get()->getSettingValue<bool>("noclip-p1")
                : Mod::get()->getSettingValue<bool>("noclip-p2");

            if (playerEnabled) {
                if (!f->hasDiedThisTick) {
                    f->hasDiedThisTick = true;
                    f->ticksDead++;
                }
                f->hasDiedThisAttempt = true;

                if (Mod::get()->getSettingValue<bool>("noclip-tint") && f->tintOverlay) {
                    double opacity = Mod::get()->getSettingValue<double>("noclip-tint-opacity");
                    f->tintOverlay->stopAllActions();
                    f->tintOverlay->setOpacity(static_cast<GLubyte>(std::clamp(opacity, 0.0, 1.0) * 255.0));
                    f->tintOverlay->runAction(CCFadeTo::create(0.35f, 0));
                }
                return;
            }
        }

        PlayLayer::destroyPlayer(player, object);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        auto f = m_fields.self();
        resetAttempt();
        f->attemptStartPercent = getCurrentPercent();
        f->runRecorded = false;
        updateStatsLabel();
    }

    void levelComplete() {
        recordRun(100.f);
        PlayLayer::levelComplete();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto f = m_fields.self();
        if (!f->didDieLastTick && f->hasDiedThisTick) {
            f->deaths++;
        }
        f->didDieLastTick = f->hasDiedThisTick;
        f->hasDiedThisTick = false;

        if (!m_levelEndAnimationStarted) {
            f->timeInLevel = static_cast<int>(m_gameState.m_currentProgress / 2);
        }

        updateStatsLabel();
    }

    void resetAttempt() {
        auto f = m_fields.self();
        f->ticksDead = 0;
        f->deaths = 0;
        f->timeInLevel = 0;
        f->hasDiedThisTick = false;
        f->didDieLastTick = false;
        f->hasDiedThisAttempt = false;
    }

    void resetStats() {
        resetAttempt();
        auto f = m_fields.self();
        f->hasBestRun = false;
        f->bestRunLength = -1.f;
        f->bestRunFrom = 0.f;
        f->bestRunTo = 0.f;
        updateStatsLabel();
    }

    void updateStatsLabel() {
        auto f = m_fields.self();
        bool noclip = Mod::get()->getSettingValue<bool>("noclip");

        if (f->noclipButtonSprite) {
            f->noclipButtonSprite->setColor(noclip ? ccc3(0, 255, 0) : ccc3(255, 255, 255));
        }

        if (f->statsLabel) {
            bool show = Mod::get()->getSettingValue<bool>("show-stats") &&
                (noclip || f->deaths > 0 || f->ticksDead > 0);
            f->statsLabel->setVisible(show);
            if (show) {
                float accuracy = 1.0f;
                if (f->timeInLevel > 0) {
                    accuracy = 1.0f - static_cast<float>(f->ticksDead) / static_cast<float>(f->timeInLevel);
                }
                accuracy = std::clamp(accuracy, 0.0f, 1.0f);

                auto text = fmt::format(
                    "Noclip Accuracy: {:.2f}%  |  Noclip Deaths: {}",
                    accuracy * 100.0f, f->deaths
                );
                f->statsLabel->setString(text.c_str());
            }
        }

        if (f->bestRunLabel) {
            bool showBest = Mod::get()->getSettingValue<bool>("show-best-run") && f->hasBestRun;
            f->bestRunLabel->setVisible(showBest);
            if (showBest) {
                auto bestText = fmt::format(
                    "Best Run: {:.0f}% -> {:.0f}%",
                    std::floor(f->bestRunFrom), std::floor(f->bestRunTo)
                );
                f->bestRunLabel->setString(bestText.c_str());
            }
        }

        int spCount = startPosCount();
        bool showSp = Mod::get()->getSettingValue<bool>("startpos-switcher") && spCount > 0;
        if (f->spPrevBtn) f->spPrevBtn->setVisible(showSp);
        if (f->spNextBtn) f->spNextBtn->setVisible(showSp);
        if (f->spLabel) {
            f->spLabel->setVisible(showSp);
            if (showSp) {
                int cur = 0;
                if (m_startPosObject && m_startPosObjects) {
                    cur = static_cast<int>(m_startPosObjects->indexOfObject(m_startPosObject)) + 1;
                }
                auto spText = fmt::format("StartPos {}/{}", cur, spCount);
                f->spLabel->setString(spText.c_str());
            }
        }
    }

    void switchStartPos(int dir) {
        int count = startPosCount();
        if (count <= 0) return;

        int index = -1;
        if (m_startPosObject) {
            index = static_cast<int>(m_startPosObjects->indexOfObject(m_startPosObject));
        }

        int next = index + dir;
        if (next < 0) next = count - 1;
        if (next >= count) next = -1;

        StartPosObject* target = nullptr;
        if (next >= 0) {
            target = static_cast<StartPosObject*>(m_startPosObjects->objectAtIndex(next));
        }
        this->switchToStartPosObject(target);
        updateStatsLabel();
    }

    void onStartPosPrev(CCObject*) {
        switchStartPos(-1);
    }

    void onStartPosNext(CCObject*) {
        switchStartPos(1);
    }

    void onToggleNoclip(CCObject*) {
        bool current = Mod::get()->getSettingValue<bool>("noclip");
        (void)Mod::get()->setSettingValue<bool>("noclip", !current);
        updateStatsLabel();
    }

    void onResetStats(CCObject*) {
        resetStats();
    }
};

class $modify(NLHardStreak, HardStreak) {
    void appendQuad(cocos2d::CCPoint const* vertices, cocos2d::ccColor4F const& color) {
        if (Mod::get()->getSettingValue<bool>("solid-wave-trail")) {
            if (color.a * 255.0f < static_cast<float>(this->getOpacity())) {
                return;
            }
        }
        HardStreak::appendQuad(vertices, color);
    }

    void updateStroke(float dt) {
        if (Mod::get()->getSettingValue<bool>("solid-wave-trail")) {
            this->setBlendFunc({ GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA });
        }
        HardStreak::updateStroke(dt);
    }
};

$on_game(Loaded) {
    listenForKeybindSettingPresses("toggle-noclip",
        [](Keybind const& keybind, bool down, bool repeat, double timestamp) {
            if (down && !repeat) {
                bool current = Mod::get()->getSettingValue<bool>("noclip");
                (void)Mod::get()->setSettingValue<bool>("noclip", !current);
            }
        }
    );

    listenForKeybindSettingPresses("reset-stats",
        [](Keybind const& keybind, bool down, bool repeat, double timestamp) {
            if (down && !repeat) {
                if (auto play = PlayLayer::get()) {
                    if (auto nl = base_cast<NLPlayLayer*>(play)) {
                        nl->resetStats();
                    }
                }
            }
        }
    );

    listenForKeybindSettingPresses("startpos-prev",
        [](Keybind const& keybind, bool down, bool repeat, double timestamp) {
            if (down && !repeat) {
                if (auto play = PlayLayer::get()) {
                    if (auto nl = base_cast<NLPlayLayer*>(play)) {
                        nl->switchStartPos(-1);
                    }
                }
            }
        }
    );

    listenForKeybindSettingPresses("startpos-next",
        [](Keybind const& keybind, bool down, bool repeat, double timestamp) {
            if (down && !repeat) {
                if (auto play = PlayLayer::get()) {
                    if (auto nl = base_cast<NLPlayLayer*>(play)) {
                        nl->switchStartPos(1);
                    }
                }
            }
        }
    );
}
