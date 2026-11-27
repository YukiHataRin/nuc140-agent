# Agent 框架選型調查（nuc140-agent）

調查日期：2026-11-27。方法：只讀 PyPI / GitHub / 官方文件與 arXiv 摘要。標「未查證」者表示沒有讀到原始來源，不可當事實引用。

## 1. 結論與建議

**不採用任何通用 agent 框架，繼續用自己的迴圈。** 但要把迴圈從「產碼 → 編譯 → 重試」升級成「產碼 → 編譯 → 假 HAL 模擬 → 檢查 → 修正」。理由如下。

1. **目前的瓶頸是驗證器，框架不提供驗證器。** 3B 編譯全過、邏輯卻錯，缺的是能判斷「有沒有等按鍵、有沒有畫方塊、第三行對不對」的 oracle。這只能靠我們自己寫的假 HAL 與事件軌跡（trace）檢查。沒有任何候選框架附帶這個東西。
2. **框架的主打功能多半用不上，或在 3B~7B 上不可靠。** 多 agent、handoff、tool calling、記憶、RAG 都不是這個流程需要的。流程是固定的線性狀態機（規格 → 計畫 → 碼 → 編譯 → 模擬 → 修正），約 30 行 Python 就能表達。
3. **tool calling 在這個模型尺寸不穩。** llama.cpp 有把 Qwen2.5-Coder-7B 對應到 Hermes 2 Pro 的原生 tool-call 處理，但 llama.cpp 有 issue 回報 Qwen2.5-Coder-7B GGUF 在多個用戶端框架下 tool call 失敗（#12279，2025-03 已關閉，部分為 llama.cpp 端修正，部分歸因於特定 GGUF 或取樣設定）。要結構化輸出，用 `response_format` 的 JSON schema 比 tool calling 穩。
4. **打包成本。** 相依越多，PyInstaller 越容易出隱性問題。本次沒有實測任何框架的 PyInstaller 行為（未查證）。

**唯一值得「小心採用」的是結構化輸出層。** 如果之後覺得手寫 schema 驗證與重試太煩，可以考慮 Instructor（MIT，薄封裝）或 PydanticAI（MIT，另附 pydantic-graph 狀態機）。目前評估是用 `pydantic` 或 `jsonschema` 加十幾行自寫重試就夠，導入收益不足以抵過新增相依。

**DSPy 可當開發期工具，不要進 exe。** 等假 HAL 檢查器做好，就能拿它當 metric，離線自動挑 few-shot 範例或調提示詞。這是之後的選項，現在不用碰。

## 2. 比較表

欄位依序為：①接 llama-server 的 OpenAI 相容端點、②3B~7B 結構化／工具呼叫可靠度、③相依與單一 exe 友善度、④授權與維護、⑤能否做產碼→編譯→模擬→檢查→修正、⑥導入成本對收益。

| 候選 | ① | ② | ③ | ④ | ⑤ | ⑥ |
|---|---|---|---|---|---|---|
| smolagents 1.26.0 | ✓ 可指向 OpenAI 相容端點 | △ CodeAgent 讓模型寫 Python 動作，不是 C；小模型社群回報不穩，且預設 prompt 很長（論壇回報 context 不足的失敗，未見系統性數據） | △ 核心輕（huggingface-hub、requests、rich、jinja2、pillow），torch 為選配 | ✓ Apache-2.0；最近 release 2026-05-29（約半年前，節奏變慢） | ✗ 執行器跑 Python，不是 C + 假 HAL；本機執行器官方說不是沙箱 | ✗ 價值對不上需求 |
| PydanticAI 2.76.0 | ✓ OpenAI 相容 provider 可設 base_url | △ 預設 ToolOutput；官方稱 PromptedOutput 對所有模型可用但最不可靠；文件未提 llama.cpp（未查證） | △ 需 Python ≥3.11；核心含 pydantic、httpx、opentelemetry-api 等 | ✓ MIT；版本很活躍 | △ 有 output validator 加重試與 pydantic-graph，可表達流程但不提供驗證內容 | △ 能取代手寫重試，收益小 |
| LangGraph 1.2.24 / LangChain | ✓ | △ 無自有保證，依模型 | △ 拉進 langchain-core 等 | ✓ MIT；活躍 | △ 狀態圖可表達，但我們的流程是線性的 | ✗ 為 30 行狀態機多背一套生態 |
| OpenAI Agents SDK 0.26.0 | △ 可用 `OpenAIChatCompletionsModel` 接自訂 base_url；要關 tracing；官方警告部分 provider 的 JSON schema 輸出會 400 或回傳畸形 | △ 同上 | △ 核心含 mcp、starlette、websockets、openai 等 | ✓ MIT；Nov 2026 仍有 release；仍是 0.x | ✗ 主打 handoff 與 guardrail，用不上 | ✗ |
| AutoGen / AG2 | AG2 1.3.4 為 Apache-2.0、輕核心；AutoGen 本體現況：未查證 | 未查證 | AG2 核心輕 | AG2 活躍；AutoGen 未查證 | ✗ 多 agent 對話為主 | ✗ |
| CrewAI 1.15.45 | △ | △ 小模型表現未查證 | ✗ 核心含 lancedb、qdrant-client、tokenizers | ✓ MIT；活躍 | ✗ 角色扮演式多 agent | ✗ |
| LlamaIndex core 0.14.26 | △ | 未查證 | ✗ 核心含 numpy、nltk、tiktoken、networkx、sqlalchemy | ✓ MIT；活躍 | ✗ 以 RAG 為主 | ✗ |
| DSPy 3.5.0 | △ 後端支援細節未查證 | △ 靠 signature 與優化器 | △ 核心有 pydantic、orjson、diskcache 等；未見 litellm 在核心清單（可能為選配，未查證） | ✓ MIT；活躍 | △ 可把模擬檢查當 metric 做離線優化 | △ 當開發期工具可考慮，不進 exe |
| Instructor 1.18.0 | ✓ 文件示範 `from_provider(..., base_url=...)` 指向 llama-cpp 伺服器 | △ 靠 JSON schema 約束，文件只示範 JSON_SCHEMA 模式 | △ 核心約 17 個套件（openai、aiohttp、pydantic、typer 等） | ✓ MIT；2026-11-26 仍有 release | ✗ 只管結構化輸出加重試 | △ 薄封裝，收益有限 |
| Outlines 1.3.3 | △ 設計以行程內推理為主；對 llama-server 的整合未查證 | ✓ 約束解碼 | △ 核心含 outlines_core（Rust 輪子） | ✓ Apache-2.0；版本號顯示持續更新（日期未查到） | ✗ | ✗ llama-server 已內建同類功能 |
| llama.cpp 內建（`response_format`、GBNF、`--jinja` tool calling） | ✓ 就是它本身 | ✓ 結構約束；△ tool calling 對 7B 有回報問題 | ✓ 零新增相依 | ✓ 官方專案 | ✗ 不是迴圈框架，但是結構輸出的最佳來源 | ✓ |
| Aider 0.86.2 | △ 經 litellm 可接 | △ 設計給強模型的 diff 編輯格式；本地小模型表現未查證 | ✗ 核心 106 個鎖版套件，含 numpy 1.26.4、scipy、litellm；Python <3.13 | △ Apache-2.0；最近 release 2026-02-12（近 9 個月無 release） | △ 有 lint / test 迴圈，但 Python API 官方說不受支援且可能不相容更動 | ✗ 當設計參考，不當相依 |
| OpenHands | △ 「any LLM」，本地細節未查證 | ✗ 為強模型設計 | ✗ 需 Node 24 加 uv；沙箱可選 Docker | ✓ MIT；非常活躍 | △ 概念上可，但整套太重 | ✗ |
| Goose | △ 86 個以上 provider；llama.cpp 端點未明載 | 未查證 | ✗ Rust 應用，不是 Python 函式庫 | ✓ Apache-2.0；Linux Foundation AAIF 專案 | ✗ | ✗ |
| Cline / Continue | — | — | ✗ IDE 擴充（未逐一查證） | 未查證 | ✗ | ✗ 直接排除 |

## 3. 兩個專題問題

### A) 約束解碼對「先輸出結構化需求清單、再寫碼」有沒有用

**有用，但只用在「清單」那一步，而且 schema 要小。**

- **能保證的事。** 結構不會壞。小模型研究顯示約束解碼可以把 schema 合法率拉到 100%（Chavan 2026，0.6B~4B，14 項任務，arXiv:2609.23742）。這省掉解析失敗的重試。
- **保證不了的事。** 內容是否正確。同一篇論文指出，約束解碼不能修好指令語意類的錯誤。另一篇「Constraint Tax」（Ray 2026，arXiv:2605.26128）量到：Qwen2.5-1.5B 做行事曆工具呼叫，prompt-only JSON 的可執行正確率 91.5%，硬 schema 下掉到 48.0%，而兩者 schema 合法率都是 100%。論文也提到 3B 仍有可量測的代價。**注意：該研究最大只測到約 1.7B，3B~7B 的外推我們沒查到直接數據。**
- **相關設計建議。** 論文歸納出「reason free, constrain late」。Tam 等（EMNLP 2024 Industry，arXiv:2408.02442）也發現格式限制越嚴，推理類任務越差，並建議把推理欄位放在答案欄位之前。因此做法是：先讓模型用自然語言簡短分析，再用 schema 約束輸出最後的清單，或在 schema 中把 `analysis` 字串欄放最前面。
- **我們這個題目的特殊優勢。** 清單內容天然是有限集合：觸發事件（按鍵 1~9）、動作（LED／七段／LCD 第幾行）、時序。用 `enum` 把這些封閉，錯誤值會直接變成不可能。

**llama-server 目前用法**（依官方 `tools/server/README.md` 與 `grammars/README.md`）：

```json
POST /v1/chat/completions
{
  "messages": [...],
  "response_format": {
    "type": "json_schema",
    "json_schema": {"name": "plan", "strict": true, "schema": { ... }}
  }
}
```

也接受簡寫 `{"type":"json_object","schema":{...}}`。注意以下幾點：

- schema 不會被加進提示詞，模型看不到，要在提示詞中另外描述欄位意義。
- 物件預設 `additionalProperties: false`。
- 不支援的 schema 關鍵字會被靜默略過，要用 `examples/json_schema_to_grammar.py` 轉成 GBNF 檢查有無警告。已知限制包括：`properties` 不能和 `anyOf`／`oneOf` 混用、`prefixItems` 壞掉、巢狀 `$ref` 壞掉、`minimum`／`maximum` 僅限整數。
- 用 `x?x?x?` 表示「最多 N 次」會讓取樣極慢，改用 `x{0,N}`。
- 同時傳 `json_schema` 與 `grammar` 會被拒（issue #11847，是否已改版：未查證）。
- llguidance 可更快、更嚴格，但要自行用 `-DLLAMA_LLGUIDANCE=ON` 並裝 Rust 編譯；官方文件未說預建二進位是否包含。**我們不需要它**，原生 GBNF 足夠。
- tool calling 需 `--jinja`，原生處理清單含 Qwen 2.5；但如上所述，建議不依賴。

### B) 有沒有「程式碼產生 + 執行結果驗證」可以借的做法

有，而且結論對我們有利：**可靠的回饋來自確定性的執行環境，不是模型自評。**

- **Self-Debug**（Chen 等，arXiv:2304.05128）：把執行結果與程式解說餵回模型。有單元測試時，MBPP 等最多提升 12%。實驗用的是大模型。
- **Is Self-Repair a Silver Bullet?**（Olausson 等，ICLR 2024，arXiv:2306.09896）：自我修復的瓶頸是回饋品質。換成較強模型或人類給的回饋後，修復成功率明顯上升。對 3B~7B 的意義：不要讓同一個小模型批評自己，錯誤訊息要由我們的檢查器產生。
- **Revisit Self-Debugging with Self-Generated Tests**（arXiv:2501.12793）：模型自己寫的測試帶有偏差；利用執行中間狀態（in-execution）可降低偏差。對我們：測試斷言要由我們預先寫好，不要讓 3B 產生。
- **CodeT**（arXiv:2207.10397）：多候選加測試一致性挑選。大模型上 HumanEval 47.0% → 65.8%。可作為「取樣 N 份、挑通過最多檢查者」的低成本替代 7B。
- **LDB**（arXiv:2402.16906）：分基本區塊追蹤中間變數值供模型判斷。需要正確測試，對我們的對應物就是「事件軌跡」。
- **TiCoder**（Lahiri 等，arXiv:2208.05950）：先用測試向使用者確認意圖。對不熟程式的使用者，可以「把清單用中文念回去請他確認」。
- **LLM-as-judge**：CodeJudgeBench（arXiv:2507.10535）顯示非推理型模型的程式碼判斷準確率低於 60%，接近隨機的 50%（取自搜尋摘要，未讀全文）。所以**不要用 3B／7B 整體判斷程式「是否符合需求」**，只讓它在有軌跡證據時回答單一是非題，這一點在小模型上是否可行：未查證。
- 嵌入式相關：HIL 與閉環評測有 arXiv:2307.03817、arXiv:2610.11447，皆只讀到摘要。

## 4. 最值得借用的設計想法

1. **假 HAL + 事件軌跡 + 劇本化輸入**。在電腦上用主機 C 編譯器把程式連同假 HAL（LED、按鍵、七段、LCD 全部只記錄呼叫與虛擬時間）編譯執行，給定劇本（例如第 0 秒無輸入、第 2 秒按鍵 1）。輸出一份精簡軌跡。來源：Self-Debug、LDB。工程提醒：`delay` 要改成推進虛擬時鐘；需要隨身碟內附主機端 C 編譯器（體積與授權：未查證）。
2. **清單轉成我們預先寫好的軌跡斷言**。例如「按鍵 1 之前 LCD 無寫入」「LCD 第 3 行出現某字串」「畫過一個矩形」。由計畫 JSON 的 enum 欄位參數化，不讓小模型生成斷言。來源：arXiv:2501.12793、Olausson。
3. **兩段式「先自由、後約束」**：自然語言簡短分析 → `response_format` 的 JSON schema 輸出清單；schema 小、用 enum，推理欄位放前面。來源：Tam 2024、Constraint Tax。
4. **有上限的修復迴圈，回饋由我們產生**。例如「檢查 2 失敗：預期第 3 行出現『Hello』，軌跡顯示寫在第 2 行」。Aider 的 lint／test 迴圈是同概念（輪數上限三輪為第三方文章說法，未查官方）。同時在重試時保留原碼做局部修改，避免重新抄範例。
5. **N 選 1 與使用者確認**。3B 取樣數份、以通過檢查數挑選（CodeT）；清單先用中文念給使用者確認（TiCoder）。

## 5. 來源

- smolagents：https://pypi.org/project/smolagents/ 、https://github.com/huggingface/smolagents 、https://huggingface.co/docs/smolagents/en/tutorials/secure_code_execution
- PydanticAI：https://pypi.org/project/pydantic-ai-slim/ 、https://pydantic.dev/docs/ai/core-concepts/output/ 、https://pydantic.dev/docs/ai/models/openai/
- OpenAI Agents SDK：https://openai.github.io/openai-agents-python/models/ 、https://pypi.org/project/openai-agents/
- LangGraph：https://pypi.org/project/langgraph/ ；AG2：https://pypi.org/project/ag2/ ；CrewAI：https://pypi.org/project/crewai/ ；LlamaIndex：https://pypi.org/project/llama-index-core/ ；DSPy：https://pypi.org/project/dspy/
- Instructor：https://pypi.org/project/instructor/ 、https://python.useinstructor.com/integrations/llama-cpp-python/ ；Outlines：https://pypi.org/project/outlines/
- llama.cpp：https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md 、https://github.com/ggml-org/llama.cpp/blob/master/grammars/README.md 、https://github.com/ggml-org/llama.cpp/blob/master/docs/function-calling.md 、https://github.com/ggml-org/llama.cpp/blob/master/docs/llguidance.md 、https://github.com/ggml-org/llama.cpp/issues/12279 、https://github.com/ggml-org/llama.cpp/issues/11847
- Aider：https://pypi.org/project/aider-chat/ 、https://github.com/Aider-AI/aider/releases 、https://aider.chat/docs/scripting.html
- OpenHands：https://github.com/All-Hands-AI/OpenHands ；Goose：https://github.com/aaif-goose/goose
- 論文：arXiv:2304.05128、2306.09896、2501.12793、2207.10397、2402.16906、2208.05950、2408.02442、2605.26128、2609.23742、2305.06599、2507.10535、2307.03817、2610.11447（網址格式 https://arxiv.org/abs/<編號>）
