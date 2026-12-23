from __future__ import annotations

import json
import traceback
from pathlib import Path

from .converter import convert_markdown_to_docx


def _write_response(path: str, response: dict) -> None:
    Path(path).write_text(
        json.dumps(response, ensure_ascii=False),
        encoding="utf-8",
    )


def run(request_json: str, response_path: str) -> str:
    response: dict
    try:
        request = json.loads(request_json)
        if not isinstance(request, dict):
            raise ValueError("导出请求必须是 JSON 对象。")
        markdown = request.get("markdown")
        output_path = request.get("outputPath")
        source_path = request.get("sourcePath")
        title = request.get("title")
        if not isinstance(markdown, str) or not isinstance(output_path, str):
            raise ValueError("导出请求缺少 Markdown 或输出路径。")
        warnings = convert_markdown_to_docx(
            markdown,
            output_path,
            source_path=source_path if isinstance(source_path, str) else None,
            title=title if isinstance(title, str) else None,
            mermaid_diagrams=request.get("mermaidDiagrams"),
        )
        response = {
            "ok": True,
            "message": "",
            "warnings": warnings,
        }
    except BaseException as exception:
        traceback.print_exc()
        response = {
            "ok": False,
            "message": str(exception) or type(exception).__name__,
            "warnings": [],
        }
    encoded = json.dumps(response, ensure_ascii=False)
    _write_response(response_path, response)
    return encoded
