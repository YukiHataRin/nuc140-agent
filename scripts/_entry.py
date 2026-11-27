"""PyInstaller 的入口：套件內的 __main__.py 用相對匯入，不能直接當打包入口，所以用絕對匯入包一層。"""
from nuc140_agent.cli import main

raise SystemExit(main())
