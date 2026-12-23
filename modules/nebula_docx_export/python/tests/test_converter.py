from __future__ import annotations

import base64
import io
from pathlib import Path

import pytest
from docx import Document
from docx.oxml.ns import qn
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

正文包含 **粗体**、*斜体*、~~删除线~~、==重点== 和
[项目主页](https://example.com)。

- 第一项
  - 子项
- [x] 已完成
- [ ] 未完成

> 引用内容

| 名称 | 状态 |
| :--- | ---: |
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
    assert "重点" in all_text(document)
    assert len(document.tables) == 1
    assert document.tables[0].cell(1, 1).text == "完成"
    assert (
        document.tables[0].cell(1, 1).paragraphs[0].alignment
        is not None
    )
    assert "☒ 已完成" in all_text(document)
    assert "☐ 未完成" in all_text(document)
    assert "print" in all_text(document)
    xml = document.element.xml
    assert "FFF2A8" in xml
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
    assert (
        document.inline_shapes[0]._inline.docPr.get("descr")
        == "示例图"
    )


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


def test_word_layout_constraints_fit_page_and_keep_rows_together(
    tmp_path: Path,
) -> None:
    tall = Image.new("RGB", (100, 2000), "orange")
    buffer = io.BytesIO()
    tall.save(buffer, "PNG")
    data_url = (
        "data:image/png;base64,"
        + base64.b64encode(buffer.getvalue()).decode("ascii")
    )
    output = tmp_path / "layout.docx"
    convert_markdown_to_docx(
        f"""| 很长的第一列名称 | 第二列 | 第三列 |
| --- | --- | --- |
| 一段会在单元格内自动换行的较长内容 | B | C |

![超高图片]({data_url})
""",
        output,
        source_path=tmp_path / "layout.md",
    )

    document = Document(output)
    section = document.sections[0]
    usable_width = section.page_width - section.left_margin - section.right_margin
    usable_height = section.page_height - section.top_margin - section.bottom_margin
    table = document.tables[0]
    assert not table.autofit
    assert table._tbl.tblPr.find(qn("w:tblLayout")).get(qn("w:type")) == "fixed"
    assert abs(sum(column.width for column in table.columns) - usable_width) < 9144
    assert all(
        row._tr.get_or_add_trPr().find(qn("w:cantSplit")) is not None
        for row in table.rows
    )
    assert document.inline_shapes[0].height <= usable_height
    normal_properties = document.styles["Normal"].element.pPr
    assert normal_properties.find(qn("w:widowControl")) is not None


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
    assert "脚注" in joined
    assert "双链" in joined
    assert "图表未取得可用渲染结果" in joined
    assert "远程图片" in joined
    assert "GitHub Alert" in joined
    assert "原始 HTML" in joined
    document = Document(output)
    assert "graph TD" in all_text(document)


def test_exports_editable_native_word_equations(tmp_path: Path) -> None:
    output = tmp_path / "equations.docx"
    warnings = convert_markdown_to_docx(
        r"""行内公式 $x^2 + \frac{1}{2}$ 和 \(a_n+b_n\)。

$$\int_0^1 x^2\,dx = \frac{1}{3}$$

\[\begin{matrix}a & b\\c & d\end{matrix}\]
""",
        output,
        source_path=tmp_path / "equations.md",
    )

    assert warnings == []
    xml = Document(output).element.xml
    assert "oMathPara" in xml
    assert xml.count("<m:oMath") >= 5
    assert "m:f" in xml
    assert "m:nary" in xml
    assert "m:m" in xml


def test_embeds_prerendered_mermaid_and_falls_back_without_asset(
    tmp_path: Path,
) -> None:
    source = "graph TD\nA[开始] --> B[结束]"
    image = Image.new("RGB", (640, 320), "white")
    buffer = io.BytesIO()
    image.save(buffer, "PNG")
    encoded = base64.b64encode(buffer.getvalue()).decode("ascii")
    output = tmp_path / "diagram.docx"

    warnings = convert_markdown_to_docx(
        f"```mermaid\n{source}\n```\n\n```mermaid\n{source}\n```",
        output,
        source_path=tmp_path / "diagram.md",
        mermaid_diagrams=[{
            "source": source,
            "pngBase64": encoded,
        }],
    )

    assert warnings == []
    document = Document(output)
    assert len(document.inline_shapes) == 2
    assert (
        document.inline_shapes[0]._inline.docPr.get("descr")
        == "mermaid 图表"
    )
    assert "A[开始]" not in all_text(document)


def test_replaces_existing_docx_atomically(tmp_path: Path) -> None:
    output = tmp_path / "existing.docx"
    output.write_bytes(b"old")

    convert_markdown_to_docx("new", output, source_path=tmp_path / "a.md")

    document = Document(output)
    assert document.paragraphs[0].text == "new"
    assert not list(tmp_path.glob(".*.tmp.docx"))


def test_ordered_lists_restart_and_keep_explicit_start(
    tmp_path: Path,
) -> None:
    output = tmp_path / "lists.docx"
    convert_markdown_to_docx(
        "3. 第三项\n4. 第四项\n\n分隔段落\n\n1. 重新开始\n2. 第二项",
        output,
        source_path=tmp_path / "lists.md",
    )
    document = Document(output)
    list_paragraphs = [
        paragraph
        for paragraph in document.paragraphs
        if paragraph.style.name == "List Number"
    ]
    identifiers = []
    for paragraph in list_paragraphs:
        identifier = paragraph._p.find(
            f"{qn('w:pPr')}/{qn('w:numPr')}/{qn('w:numId')}"
        )
        assert identifier is not None
        identifiers.append(identifier.get(qn("w:val")))

    assert len(identifiers) == 4
    assert identifiers[0] == identifiers[1]
    assert identifiers[2] == identifiers[3]
    assert identifiers[0] != identifiers[2]

    numbering = document.part.numbering_part.element
    first_instance = next(
        node for node in numbering.findall(qn("w:num"))
        if node.get(qn("w:numId")) == identifiers[0]
    )
    start = first_instance.find(
        f"{qn('w:lvlOverride')}/{qn('w:startOverride')}"
    )
    assert start is not None
    assert start.get(qn("w:val")) == "3"


def test_rejects_missing_output_directory(tmp_path: Path) -> None:
    with pytest.raises(RuntimeError, match="导出目录不存在"):
        convert_markdown_to_docx(
            "text",
            tmp_path / "missing" / "a.docx",
            source_path=tmp_path / "a.md",
        )
