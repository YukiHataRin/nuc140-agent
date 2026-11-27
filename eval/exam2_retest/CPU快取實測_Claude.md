# CPU 快取實測（Claude，11/15 23:40）
- 機器：AMD Ryzen 9 8940HX（16 核），bin\ CPU 版 llama-server，gptoss20b low ctx 32768，同一個 system（Get-SystemPrompt next），依序重播 run_A 的 item1～item2 prompt，max_tokens 200。結果：cpu_replay\replay.jsonl。
- 快取在 CPU 上有效：第 1 輪 24,784 全部處理；之後每輪 cache_n=24,267，只重新處理 1,231～2,254 token。
- 本機速度：prefill 約 90～120 tok/s，生成約 10.5 tok/s。學校生成 6.5～7.8 tok/s，約本機的 0.62～0.74 倍 → 學校 prefill 推估約 60～90 tok/s（#33 用的 45 是沒快取的悲觀值）。
- 用 run_A 每輪實際 prompt_n（快取後）和生成數重算考場時間（每輪 +180 秒人工、15:35 起算）：
  - prefill 45、生成 6.5：P3 全部 17:24 前、P4+EX 18:34、P5 19:40 → 87 分（P4/EX/P5 打八折，P6 未過）
  - prefill 75、生成 6.5：P4+EX 18:25、P5 19:28 → 87 分
  - prefill 75、生成 7.7：P4+EX 18:07、P5 19:04 → 87 分
- 結論：快取有效時，每輪時間的大頭是「生成」（2,300～4,600 token ≈ 6～12 分鐘），prefill 每輪只剩約 0.5～1 分鐘。下一步最值得做的是減少每輪輸出（只輸出改動的函式），以及避免 overthink（每次浪費 3,001 token ≈ 7.7 分鐘）。
