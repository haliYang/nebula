from __future__ import annotations

import base64
import io
from pathlib import Path

import pytest
from docx import Document
from PIL import Image

from nebula_docx import convert_markdown_to_docx


def all_text(document) -> str:
    values = [paragraph.text for paragraph in document.paragraphs]
    for table in document.tables:
        for row in table.rows:
            values.extend(cell.text for cell in row.cells)
    return "\n".join(values)


def test_converts_core_blocks_and_preserves_current_buffer(tmp_path: Path) -> None:
    output = tmp_path / "report.docx"
    warnings = convert_markdown_to_docx(
        """# 项目报告

正文包含 **粗体**、*斜体*、~~删除线~~ 和 [项目主页](https://example.com)。

- 第一项
  - 子项
- [x] 已完成
- [ ] 未完成

> 引用内容

| 名称 | 状态 |
| --- | --- |
| 编辑器 | 完成 |

```python
print("hello")
```
""",
        output,
        source_path=tmp_path / "report.md",
    )

    assert warnings == []
    document = Document(output)
    assert document.paragraphs[0].text == "项目报告"
    assert document.paragraphs[0].style.name == "Heading 1"
    assert "粗体" in all_text(document)
    assert "项目主页" in all_text(document)
    assert len(document.tables) == 1
    assert document.tables[0].cell(1, 1).text == "完成"
    assert "☒ 已完成" in all_text(document)
    assert "☐ 未完成" in all_text(document)
    assert "print" in all_text(document)
    xml = document.element.xml
    assert "w:hyperlink" in xml
    assert any(
        relationship.is_external
        and relationship.target_ref == "https://example.com"
        for relationship in document.part.rels.values()
    )
    assert "w:strike" in xml


def test_embeds_data_url_image_at_content_width(tmp_path: Path) -> None:
    output = tmp_path / "image.docx"
    image = Image.new("RGB", (320, 180), "navy")
    buffer = io.BytesIO()
    image.save(buffer, "PNG")
    data_url = (
        "data:image/png;base64,"
        + base64.b64encode(buffer.getvalue()).decode("ascii")
    )

    warnings = convert_markdown_to_docx(
        f"![示例图]({data_url})", output, source_path=tmp_path / "note.md"
    )

    assert warnings == []
    document = Document(output)
    assert len(document.inline_shapes) == 1
    assert document.inline_shapes[0].width <= document.sections[0].page_width


def test_embeds_relative_and_file_url_images(tmp_path: Path) -> None:
    image_path = tmp_path / "图片 示例.png"
    Image.new("RGB", (96, 64), "teal").save(image_path)
    output = tmp_path / "local-images.docx"

    warnings = convert_markdown_to_docx(
        "![相对路径](图片%20示例.png)\n\n"
        f"![文件 URL]({image_path.as_uri()})",
        output,
        source_path=tmp_path / "note.md",
    )

    assert warnings == []
    assert len(Document(output).inline_shapes) == 2


def test_reports_lossy_features_instead_of_claiming_fidelity(
    tmp_path: Path,
) -> None:
    output = tmp_path / "complex.docx"
    warnings = convert_markdown_to_docx(
        """![远程图](https://example.com/image.png)

公式 $x^2$，脚注 [^1]，双链 [[另一篇]]。

```mermaid
graph TD
A --> B
```

> [!NOTE]
> 提醒

[^1]: 内容

<div>原始块</div>
""",
        output,
        source_path=tmp_path / "complex.md",
    )

    joined = "\n".join(warnings)
    assert "公式" in joined
    assert "脚注" in joined
    assert "双链" in joined
    assert "Mermaid" in joined
    assert "远程图片" in joined
    assert "GitHub Alert" in joined
    assert "原始 HTML" in joined
    document = Document(output)
    assert "graph TD" in all_text(document)


def test_replaces_existing_docx_atomically(tmp_path: Path) -> None:
    output = tmp_path / "existing.docx"
    output.write_bytes(b"old")

    convert_markdown_to_docx("new", output, source_path=tmp_path / "a.md")

    document = Document(output)
    assert document.paragraphs[0].text == "new"
    assert not list(tmp_path.glob(".*.tmp.docx"))


def test_rejects_missing_output_directory(tmp_path: Path) -> None:
    with pytest.raises(RuntimeError, match="导出目录不存在"):
        convert_markdown_to_docx(
            "text",
            tmp_path / "missing" / "a.docx",
            source_path=tmp_path / "a.md",
        )
