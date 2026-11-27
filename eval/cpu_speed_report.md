# CPU 提速驗證
- 學校回報生成 7.6～7.8 tok/s、首項 245.6 秒。這台的 A/B 與學校速度分開記。
- 本機 llama-tokenize 計數：原 rules＋exam.h 10,150 tokens，原完整 system 10,477，精簡 system 7,263。相對完整 system 減少 30.7%，相對 rules＋header 約 28.4%。
- staging 已做 CPU 設計與程式輪共用 system／題幹，程式輪把設計／一個範例留在前綴，之後才放 answer.c 和本輪指示。Windows PS 5.1 語法檢查通過。
- 執行緒調校量五組，將 10,000/prefill＋3,000/gen 最短組合寫成同機 CPU 設定。五次 3k prefill 依學校 45 tok/s 單計約 333 秒，因此 4 分鐘模式以同樣的 1,100/64 試跑各組，完整 3,000/128 可用參數另測。
- E4 尚在運作。CPU 真實 A/B 與快取計數將使用隔離 Keil 副本，等 E4 釋放模型後接續。live 未改。