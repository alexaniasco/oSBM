#include "StarQuestTemplateDatabase.hpp"
#include "StarRoot.hpp"
#include "StarAssets.hpp"
#include "StarRoot.hpp"
#include "StarJson.hpp"
#include "StarJsonExtra.hpp"
#include "StarJsonBuilder.hpp"

namespace Star {

QuestTemplate::QuestTemplate(Json const& config) {
  this->config = config;
  templateId = config.getString("id");
  title = config.getString("title", "");
  text = config.getString("text", "");
  completionText = config.getString("completionText", "");
  failureText = config.getString("failureText", "");

  parameterTypes = {};
  parameterExamples = {};
  for (auto entry : config.getObject("parameters", JsonObject{})) {
    parameterTypes[entry.first] = entry.second.getString("type");
    if (entry.second.contains("example"))
      parameterExamples[entry.first] = entry.second.get("example");
  }

  moneyRange = jsonToVec2U(config.get("moneyRange", JsonArray{0, 0}));
  for (auto options : config.getArray("rewards", {})) {
    List<ItemDescriptor> rewardOption;
    for (auto entry : options.iterateArray()) {
      rewardOption.append(ItemDescriptor(entry));
    }
    rewards.append(rewardOption);
  }
  rewardParameters = config.getArray("rewardParameters", {}).transformed(mem_fn(&Json::toString));
  completionCinema = config.optString("completionCinema");
  canBeAbandoned = config.getBool("canBeAbandoned", true);
  ephemeral = config.getBool("ephemeral", false);
  showInLog = config.getBool("showInLog", true);
  showAcceptDialog = config.getBool("showAcceptDialog", true);
  showCompleteDialog = config.getBool("showCompleteDialog", true);
  showFailDialog = config.getBool("showFailDialog", true);
  mainQuest = config.getBool("mainQuest", false);
  hideCrossServer = config.getBool("hideCrossServer", false);
  questGiverIndicator = config.getString("questGiverIndicator", "questgiver");
  questReceiverIndicator = config.getString("questReceiverIndicator", "questreceiver");
  prerequisiteQuests = jsonToStringList(config.get("prerequisites", JsonArray{}));
  requiredShipLevel = config.optUInt("requiredShipLevel");
  requiredItems = config.getArray("requiredItems", {}).transformed([](Json item) { return ItemDescriptor(item); });

  updateDelta = config.getUInt("updateDelta", 10);
  script = config.optString("script");
  scriptConfig = config.getObject("scriptConfig", JsonObject{});

  if (auto guiConfigs = config.opt("guiConfigs")) {
    newQuestGuiConfig = guiConfigs->optString("newQuest");
    questCompleteGuiConfig = guiConfigs->optString("questComplete");
    questFailedGuiConfig = guiConfigs->optString("questFailed");
  }
}

QuestTemplateDatabase::QuestTemplateDatabase() {
  auto assets = Root::singleton().assets();
  auto& files = assets->scanExtension("questtemplate");
  assets->queueJsons(files);
  for (auto& qt : files) {
    auto questTemplate = make_shared<QuestTemplate>(assets->json(qt));
    questTemplate->path = qt;
    if (!m_templates.insert(questTemplate->templateId, questTemplate).second)
      throw StarException(strf("Duplicate quest template '{}'", questTemplate->templateId));
  }
}

List<String> QuestTemplateDatabase::allQuestTemplateIds() const {
  return m_templates.keys();
}

QuestTemplatePtr QuestTemplateDatabase::questTemplate(String const& templateId) const {
  if (!m_templates.contains(templateId)) {
    Logger::error("No quest template found for id '{}'", templateId);
    return {};
  }
  return m_templates.get(templateId);
}

Maybe<String> QuestTemplateDatabase::unpatchedText(String const& templateId, String const& field) const {
  auto questTemplate = m_templates.maybe(templateId);
  if (!questTemplate)
    return {};
  MutexLocker locker(m_unpatchedMutex);
  if (!m_unpatchedConfigs.contains(templateId)) {
    Json config;
    try {
      // Assets::bytes is the raw file; json() would apply the patches.
      auto bytes = Root::singleton().assets()->bytes((*questTemplate)->path);
      config = inputUtf8Json(bytes->begin(), bytes->end(), JsonParseType::Top);
    } catch (std::exception const& e) {
      Logger::warn("Could not read unpatched quest template '{}': {}", (*questTemplate)->path, outputException(e, false));
    }
    m_unpatchedConfigs[templateId] = config;
  }
  auto const& config = m_unpatchedConfigs.get(templateId);
  if (!config.isType(Json::Type::Object))
    return {};
  return config.optString(field);
}

}
