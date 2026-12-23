from __future__ import annotations

import base64
import io
import os
import re
import tempfile
import uuid
import zipfile
from pathlib import Path
from urllib.parse import unquote, urlparse
from urllib.request import url2pathname

from latex2mathml.converter import convert as latex_to_mathml
from mathml2omml import convert as mathml_to_omml
from docx import Document
from docx.enum.table import WD_CELL_VERTICAL_ALIGNMENT, WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement, parse_xml
from docx.oxml.ns import nsdecls, qn
from docx.shared import Inches, Mm, Pt, RGBColor
from markdown_it import MarkdownIt
from mdit_py_plugins.dollarmath import dollarmath_plugin
from PIL import Image, UnidentifiedImageError


_REMOTE_SCHEMES = {"http", "https"}
_DATA_IMAGE = re.compile(
    r"^data:image/(?:png|jpe?g|gif|bmp|webp|tiff?);base64,",
    re.IGNORECASE,
)
_WIDTH_IN_TITLE = re.compile(
    r"(?:^|[|;,\s])(?:width=)?(\d{2,5})x(\d{2,5})(?:$|[;,\s])",
    re.IGNORECASE,
)
_TASK_PREFIX = re.compile(r"^\[([ xX])\]\s+")
_HIGHLIGHT = re.compile(r"==([^=\n]+)==")
_FENCE_OPEN = re.compile(r"^ {0,3}(`{3,}|~{3,})")
_INLINE_CODE = re.compile(r"(`+)(.+?)\1", re.DOTALL)
_DISPLAY_BRACKET_MATH = re.compile(r"\\\[([\s\S]*?)\\\]")
_INLINE_BRACKET_MATH = re.compile(r"\\\(([\s\S]*?)\\\)")
_MERMAID_LANGUAGE = re.compile(
    r"^ {0,3}(?:`{3,}|~{3,})[ \t]*"
    r"(?:mermaid|graphviz|dot|plantuml|mindmap|flowchart)\b",
    re.IGNORECASE | re.MULTILINE,
)


class DocxExportError(RuntimeError):
    """An actionable conversion error suitable for display to the user."""


def _normalize_math_delimiters(markdown: str) -> str:
    """Map LaTeX bracket delimiters to the dollar form parsed by plugins."""

    lines = markdown.splitlines(keepends=True)
    output: list[str] = []
    pending: list[str] = []
    fence: tuple[str, int] | None = None

    def replace_outside_inline_code(text: str) -> str:
        result: list[str] = []
        position = 0
        for match in _INLINE_CODE.finditer(text):
            segment = text[position:match.start()]
            segment = _DISPLAY_BRACKET_MATH.sub(
                lambda item: "$$" + item.group(1) + "$$", segment
            )
            segment = _INLINE_BRACKET_MATH.sub(
                lambda item: "$" + item.group(1) + "$", segment
            )
            result.append(segment)
            result.append(match.group(0))
            position = match.end()
        segment = text[position:]
        segment = _DISPLAY_BRACKET_MATH.sub(
            lambda item: "$$" + item.group(1) + "$$", segment
        )
        segment = _INLINE_BRACKET_MATH.sub(
            lambda item: "$" + item.group(1) + "$", segment
        )
        result.append(segment)
        return "".join(result)

    def flush_pending() -> None:
        if pending:
            output.append(replace_outside_inline_code("".join(pending)))
            pending.clear()

    for line in lines:
        if fence is not None:
            output.append(line)
            marker, length = fence
            closing = re.match(
                rf"^ {{0,3}}{re.escape(marker)}{{{length},}}[ \t]*(?:\r?\n)?$",
                line,
            )
            if closing:
                fence = None
            continue
        opening = _FENCE_OPEN.match(line)
        if opening:
            flush_pending()
            marker = opening.group(1)[0]
            fence = (marker, len(opening.group(1)))
            output.append(line)
            continue
        pending.append(line)
    flush_pending()
    return "".join(output)


def _diagram_key(source: str) -> str:
    return source.replace("\r\n", "\n").rstrip()


def _omml_element(latex: str, display: bool):
    mathml = latex_to_mathml(latex.strip())
    omml = mathml_to_omml(mathml)
    if display:
        return parse_xml(
            f'<m:oMathPara {nsdecls("m", "w")}>'
            '<m:oMathParaPr><m:jc m:val="center"/></m:oMathParaPr>'
            f"{omml}</m:oMathPara>"
        )
    if not omml.startswith("<m:oMath>"):
        raise DocxExportError("公式转换器返回了未知的 OMML 结构。")
    return parse_xml(
        omml.replace(
            "<m:oMath>",
            f'<m:oMath {nsdecls("m")}>',
            1,
        )
    )


def _display_width(value: str) -> float:
    import unicodedata

    return sum(
        2.0 if unicodedata.east_asian_width(character) in {"W", "F"} else 1.0
        for character in value
    )


def _set_east_asia_font(style_or_run, font_name: str) -> None:
    properties = style_or_run.element.get_or_add_rPr()
    fonts = properties.get_or_add_rFonts()
    fonts.set(qn("w:eastAsia"), font_name)


def _shade(element, fill: str, successors: set[str] | None = None) -> None:
    shading = OxmlElement("w:shd")
    shading.set(qn("w:val"), "clear")
    shading.set(qn("w:color"), "auto")
    shading.set(qn("w:fill"), fill)
    if successors:
        for index, child in enumerate(element):
            if child.tag in successors:
                element.insert(index, shading)
                return
    element.append(shading)


def _set_bottom_border(paragraph, color: str = "B8C2CC") -> None:
    properties = paragraph._p.get_or_add_pPr()
    borders = OxmlElement("w:pBdr")
    bottom = OxmlElement("w:bottom")
    bottom.set(qn("w:val"), "single")
    bottom.set(qn("w:sz"), "8")
    bottom.set(qn("w:space"), "1")
    bottom.set(qn("w:color"), color)
    borders.append(bottom)
    properties.append(borders)


def _add_page_number(paragraph) -> None:
    paragraph.alignment = WD_ALIGN_PARAGRAPH.RIGHT
    run = paragraph.add_run()
    run.font.name = "Calibri"
    run.font.size = Pt(9)
    run.font.color.rgb = RGBColor(0x70, 0x7A, 0x86)
    begin = OxmlElement("w:fldChar")
    begin.set(qn("w:fldCharType"), "begin")
    instruction = OxmlElement("w:instrText")
    instruction.set(qn("xml:space"), "preserve")
    instruction.text = " PAGE "
    separate = OxmlElement("w:fldChar")
    separate.set(qn("w:fldCharType"), "separate")
    end = OxmlElement("w:fldChar")
    end.set(qn("w:fldCharType"), "end")
    run._r.extend([begin, instruction, separate, end])


def _prepare_document(document, title: str) -> None:
    section = document.sections[0]
    section.page_width = Mm(210)
    section.page_height = Mm(297)
    section.top_margin = Mm(24)
    section.bottom_margin = Mm(22)
    section.left_margin = Mm(25)
    section.right_margin = Mm(25)
    section.header_distance = Mm(10)
    section.footer_distance = Mm(10)

    normal = document.styles["Normal"]
    normal.font.name = "Calibri"
    normal.font.size = Pt(10.5)
    normal.font.color.rgb = RGBColor(0x20, 0x25, 0x2B)
    _set_east_asia_font(normal, "Microsoft YaHei")
    normal.paragraph_format.space_after = Pt(6)
    normal.paragraph_format.line_spacing = 1.35
    normal.element.get_or_add_pPr().get_or_add_widowControl()

    for level in range(1, 7):
        style = document.styles[f"Heading {level}"]
        style.font.name = "Calibri"
        style.font.color.rgb = RGBColor(0x1F, 0x3A, 0x5F)
        style.font.bold = True
        _set_east_asia_font(style, "Microsoft YaHei")
        style.paragraph_format.keep_with_next = True
        style.paragraph_format.space_before = Pt(
            max(8, 22 - level * 2)
        )
        style.paragraph_format.space_after = Pt(6)

    for name in ("Quote",):
        try:
            quote = document.styles[name]
        except KeyError:
            continue
        quote.font.color.rgb = RGBColor(0x52, 0x5C, 0x67)
        quote.font.italic = False
        quote.paragraph_format.left_indent = Mm(7)

    code = document.styles.add_style(
        "Nebula Code", style_type=1
    )
    code.base_style = normal
    code.font.name = "Consolas"
    code.font.size = Pt(9)
    code.font.color.rgb = RGBColor(0x24, 0x29, 0x2F)
    _set_east_asia_font(code, "Microsoft YaHei")
    code.paragraph_format.left_indent = Mm(3)
    code.paragraph_format.right_indent = Mm(3)
    code.paragraph_format.space_before = Pt(4)
    code.paragraph_format.space_after = Pt(8)
    code.paragraph_format.line_spacing = 1.1

    image = document.styles.add_style(
        "Nebula Image", style_type=1
    )
    image.base_style = normal
    image.paragraph_format.alignment = WD_ALIGN_PARAGRAPH.CENTER
    image.paragraph_format.keep_together = True

    caption = document.styles.add_style(
        "Nebula Caption", style_type=1
    )
    caption.base_style = normal
    caption.font.size = Pt(9)
    caption.font.italic = True
    caption.font.color.rgb = RGBColor(0x65, 0x70, 0x7B)
    caption.paragraph_format.alignment = WD_ALIGN_PARAGRAPH.CENTER

    equation = document.styles.add_style(
        "Nebula Equation", style_type=1
    )
    equation.base_style = normal
    equation.font.name = "Cambria Math"
    equation.font.size = Pt(11)
    equation.paragraph_format.alignment = WD_ALIGN_PARAGRAPH.CENTER
    equation.paragraph_format.keep_together = True
    equation.paragraph_format.space_before = Pt(6)
    equation.paragraph_format.space_after = Pt(8)

    document.core_properties.title = title
    document.core_properties.subject = "由 Nebula 编辑器导出"
    document.core_properties.author = ""
    document.core_properties.comments = (
        "Generated by Nebula Markdown Editor"
    )
    _add_page_number(section.footer.paragraphs[0])


class _DocxRenderer:
    def __init__(
        self,
        document,
        base_dir: Path,
        temporary_dir: Path,
        mermaid_images: dict[str, bytes] | None = None,
    ) -> None:
        self.document = document
        self.base_dir = base_dir.resolve()
        self.temporary_dir = temporary_dir
        self.warnings: list[str] = []
        self._seen_warnings: set[str] = set()
        self._content_width_inches = self._calculate_content_width()
        self._content_height_inches = self._calculate_content_height()
        self._mermaid_images = mermaid_images or {}
        self._image_counter = 0

    def warn(self, message: str) -> None:
        if message not in self._seen_warnings:
            self._seen_warnings.add(message)
            self.warnings.append(message)

    def _calculate_content_width(self) -> float:
        section = self.document.sections[0]
        usable_emu = section.page_width - section.left_margin - section.right_margin
        return usable_emu / 914400

    def _calculate_content_height(self) -> float:
        section = self.document.sections[0]
        usable_emu = (
            section.page_height - section.top_margin - section.bottom_margin
        )
        return usable_emu / 914400

    @staticmethod
    def _closing_index(
        tokens, opening_index: int, open_type: str, close_type: str
    ) -> int:
        depth = 0
        for index in range(opening_index, len(tokens)):
            token_type = tokens[index].type
            if token_type == open_type:
                depth += 1
            elif token_type == close_type:
                depth -= 1
                if depth == 0:
                    return index
        raise DocxExportError(f"Markdown 中未闭合的 {open_type}")

    def render(self, tokens) -> None:
        self._render_blocks(tokens, 0, len(tokens), self.document)

    def _render_blocks(
        self,
        tokens,
        start: int,
        end: int,
        container,
        paragraph_style: str | None = None,
        quote_depth: int = 0,
        list_depth: int = 0,
        numbering_id: int | None = None,
    ) -> None:
        index = start
        while index < end:
            token = tokens[index]
            token_type = token.type
            if token_type == "heading_open":
                close = self._closing_index(
                    tokens, index, "heading_open", "heading_close"
                )
                level = int(token.tag[1:])
                paragraph = container.add_paragraph(
                    style=f"Heading {level}"
                )
                self._render_inline(
                    paragraph,
                    self._inline_children(tokens, index + 1, close),
                )
                index = close + 1
                continue

            if token_type == "paragraph_open":
                close = index + 1
                while close < end and tokens[close].type != "paragraph_close":
                    close += 1
                style = paragraph_style
                if quote_depth and not style:
                    style = "Quote"
                if self._paragraph_is_only_image(tokens, index + 1, close):
                    style = "Nebula Image"
                paragraph = container.add_paragraph(style=style)
                if numbering_id is not None and list_depth:
                    numbering = OxmlElement("w:numPr")
                    level = OxmlElement("w:ilvl")
                    level.set(qn("w:val"), str(max(0, list_depth - 1)))
                    identifier = OxmlElement("w:numId")
                    identifier.set(qn("w:val"), str(numbering_id))
                    numbering.extend([level, identifier])
                    paragraph._p.get_or_add_pPr().append(numbering)
                self._render_inline(
                    paragraph,
                    self._inline_children(tokens, index + 1, close),
                    task_prefix=bool(
                        style and style.startswith("List ")
                    ),
                )
                index = close + 1
                continue

            if token_type in ("bullet_list_open", "ordered_list_open"):
                is_ordered = token_type == "ordered_list_open"
                close_type = (
                    "ordered_list_close" if is_ordered else "bullet_list_close"
                )
                close = self._closing_index(
                    tokens, index, token_type, close_type
                )
                self._render_list(
                    tokens,
                    index + 1,
                    close,
                    container,
                    ordered=is_ordered,
                    depth=list_depth + 1,
                    quote_depth=quote_depth,
                    start_value=int(token.attrGet("start") or 1),
                )
                index = close + 1
                continue

            if token_type == "blockquote_open":
                close = self._closing_index(
                    tokens, index, "blockquote_open", "blockquote_close"
                )
                self._render_blocks(
                    tokens,
                    index + 1,
                    close,
                    container,
                    paragraph_style="Quote",
                    quote_depth=quote_depth + 1,
                    list_depth=list_depth,
                    numbering_id=numbering_id,
                )
                index = close + 1
                continue

            if token_type in ("math_block", "math_block_label"):
                paragraph = container.add_paragraph(
                    style="Nebula Equation"
                )
                self._append_math(
                    paragraph,
                    token.content,
                    display=True,
                    markup=token.markup or "$$",
                )
                index += 1
                continue

            if token_type in ("fence", "code_block"):
                self._add_code_block(container, token)
                index += 1
                continue

            if token_type == "table_open":
                close = self._closing_index(
                    tokens, index, "table_open", "table_close"
                )
                self._render_table(tokens, index + 1, close, container)
                index = close + 1
                continue

            if token_type == "hr":
                paragraph = container.add_paragraph()
                paragraph.paragraph_format.space_after = Pt(8)
                _set_bottom_border(paragraph)
                index += 1
                continue

            if token_type == "html_block":
                self.warn("原始 HTML 块暂按普通文本导出，未执行其中的标记。")
                container.add_paragraph(token.content.rstrip())
                index += 1
                continue

            index += 1

    def _render_list(
        self,
        tokens,
        start: int,
        end: int,
        container,
        *,
        ordered: bool,
        depth: int,
        quote_depth: int,
        start_value: int,
    ) -> None:
        style_base = "List Number" if ordered else "List Bullet"
        style_name = style_base if depth == 1 else f"{style_base} {min(depth, 3)}"
        try:
            self.document.styles[style_name]
        except KeyError:
            style_name = style_base
        numbering_id = None
        if ordered:
            numbering_id = self._create_numbering(
                style_name, depth, start_value
            )

        index = start
        while index < end:
            if tokens[index].type != "list_item_open":
                index += 1
                continue
            close = self._closing_index(
                tokens, index, "list_item_open", "list_item_close"
            )
            self._render_blocks(
                tokens,
                index + 1,
                close,
                container,
                paragraph_style=style_name,
                quote_depth=quote_depth,
                list_depth=depth,
                numbering_id=numbering_id,
            )
            index = close + 1

    def _create_numbering(
        self, style_name: str, depth: int, start: int
    ) -> int:
        style = self.document.styles[style_name]
        style_num_id = style.element.find(
            f"{qn('w:pPr')}/{qn('w:numPr')}/{qn('w:numId')}"
        )
        if style_num_id is None:
            raise DocxExportError(
                f"Word 列表样式缺少编号定义：{style_name}"
            )
        numbering = self.document.part.numbering_part.element
        source_id = style_num_id.get(qn("w:val"))
        source = next(
            (
                node for node in numbering.findall(qn("w:num"))
                if node.get(qn("w:numId")) == source_id
            ),
            None,
        )
        if source is None:
            raise DocxExportError(
                f"Word 编号定义不存在：{source_id}"
            )
        abstract_id = source.find(qn("w:abstractNumId"))
        if abstract_id is None:
            raise DocxExportError(
                f"Word 编号缺少抽象定义：{source_id}"
            )

        identifiers = [
            int(node.get(qn("w:numId")))
            for node in numbering.findall(qn("w:num"))
            if (node.get(qn("w:numId")) or "").isdigit()
        ]
        new_id = max(identifiers, default=0) + 1
        instance = OxmlElement("w:num")
        instance.set(qn("w:numId"), str(new_id))
        abstract = OxmlElement("w:abstractNumId")
        abstract.set(qn("w:val"), abstract_id.get(qn("w:val")))
        instance.append(abstract)
        override = OxmlElement("w:lvlOverride")
        override.set(qn("w:ilvl"), str(max(0, depth - 1)))
        start_override = OxmlElement("w:startOverride")
        start_override.set(qn("w:val"), str(start))
        override.append(start_override)
        instance.append(override)
        numbering.append(instance)
        return new_id

    @staticmethod
    def _inline_children(tokens, start: int, end: int):
        for index in range(start, end):
            if tokens[index].type == "inline":
                return tokens[index].children or []
        return []

    @staticmethod
    def _paragraph_is_only_image(tokens, start: int, end: int) -> bool:
        for index in range(start, end):
            if tokens[index].type != "inline":
                continue
            children = tokens[index].children or []
            meaningful = [
                child for child in children
                if not (
                    child.type == "text" and not child.content.strip()
                )
            ]
            return bool(meaningful) and all(
                child.type == "image" for child in meaningful
            )
        return False

    def _add_code_block(self, container, token) -> None:
        language = (token.info or "").strip().split(maxsplit=1)
        language_name = language[0].lower() if language else ""
        png = self._mermaid_images.get(_diagram_key(token.content))
        if png:
            try:
                with Image.open(io.BytesIO(png)) as image:
                    width, height = image.size
                    dpi = image.info.get("dpi", (192, 192))
                    dpi_x = float(dpi[0]) if dpi and float(dpi[0]) > 1 else 192.0
                    dpi_y = float(dpi[1]) if dpi and float(dpi[1]) > 1 else dpi_x
                paragraph = container.add_paragraph(style="Nebula Image")
                shape = paragraph.add_run().add_picture(
                    io.BytesIO(png),
                    width=Mm(
                        self._bounded_image_width(
                            width, height, dpi_x, dpi_y
                        )
                        * 25.4
                    ),
                )
                shape._inline.docPr.set(
                    "descr", f"{language_name or 'Mermaid'} 图表"
                )
                shape._inline.docPr.set("title", language_name or "Mermaid")
                return
            except (OSError, ValueError, UnidentifiedImageError):
                pass
        if language_name in {
            "mermaid", "graphviz", "dot", "plantuml", "mindmap", "flowchart"
        }:
            self.warn(
                "图表未取得可用渲染结果，暂以代码形式导出。"
            )
        paragraph = container.add_paragraph(style="Nebula Code")
        _shade(paragraph._p.get_or_add_pPr(), "F3F5F7")
        run = paragraph.add_run(token.content.rstrip("\n").replace("\t", "    "))
        run.font.name = "Consolas"
        _set_east_asia_font(run, "Microsoft YaHei")

    def _render_table(self, tokens, start: int, end: int, container) -> None:
        rows: list[tuple[bool, list[tuple[list, object]]]] = []
        index = start
        while index < end:
            token = tokens[index]
            if token.type != "tr_open":
                index += 1
                continue
            row_close = self._closing_index(
                tokens, index, "tr_open", "tr_close"
            )
            cells = []
            header = False
            cell_index = index + 1
            while cell_index < row_close:
                cell = tokens[cell_index]
                if cell.type not in ("th_open", "td_open"):
                    cell_index += 1
                    continue
                header = cell.type == "th_open"
                close_type = "th_close" if header else "td_close"
                cell_close = self._closing_index(
                    tokens, cell_index, cell.type, close_type
                )
                cell_style = str(cell.attrGet("style") or "").lower()
                alignment = None
                if "center" in cell_style:
                    alignment = WD_ALIGN_PARAGRAPH.CENTER
                elif "right" in cell_style:
                    alignment = WD_ALIGN_PARAGRAPH.RIGHT
                cells.append((
                    self._inline_children(
                        tokens, cell_index + 1, cell_close
                    ),
                    alignment,
                ))
                cell_index = cell_close + 1
            rows.append((header, cells))
            index = row_close + 1

        if not rows:
            return
        columns = max(len(cells) for _, cells in rows)
        table = container.add_table(rows=len(rows), cols=columns)
        try:
            table.style = "Table Grid"
        except KeyError:
            pass
        table.alignment = WD_TABLE_ALIGNMENT.CENTER
        table.autofit = False

        weights = [4.0] * columns
        for _, cells in rows:
            for column_index, (children, _) in enumerate(cells):
                text = "".join(
                    child.content
                    for child in children
                    if child.type in ("text", "code_inline")
                )
                weights[column_index] = max(
                    weights[column_index],
                    min(40.0, _display_width(text)),
                )
        column_widths = self._column_widths(weights)
        for column_index, width_inches in enumerate(column_widths):
            table.columns[column_index].width = Inches(width_inches)

        for row_index, (header, cells) in enumerate(rows):
            row_properties = table.rows[row_index]._tr.get_or_add_trPr()
            cant_split = OxmlElement("w:cantSplit")
            row_properties.append(cant_split)
            for column_index in range(columns):
                cell = table.cell(row_index, column_index)
                cell.width = Inches(column_widths[column_index])
                cell.vertical_alignment = WD_CELL_VERTICAL_ALIGNMENT.CENTER
                paragraph = cell.paragraphs[0]
                paragraph.paragraph_format.space_after = Pt(0)
                paragraph.paragraph_format.line_spacing = 1.15
                if column_index < len(cells):
                    inline_children, alignment = cells[column_index]
                    if alignment is not None:
                        paragraph.alignment = alignment
                    self._render_inline(
                        paragraph,
                        inline_children,
                        initial_format={"bold": True} if header else None,
                    )
                if header:
                    _shade(
                        cell._tc.get_or_add_tcPr(),
                        "E8EEF5",
                        {
                            qn("w:noWrap"),
                            qn("w:tcMar"),
                            qn("w:textDirection"),
                            qn("w:tcFitText"),
                            qn("w:vAlign"),
                            qn("w:hideMark"),
                        },
                    )

        table_pr = table._tbl.tblPr
        width = table_pr.find(qn("w:tblW"))
        if width is None:
            width = OxmlElement("w:tblW")
            table_pr.append(width)
        width.set(qn("w:type"), "dxa")
        width.set(qn("w:w"), str(round(sum(column_widths) * 1440)))
        table_look = table_pr.find(qn("w:tblLook"))
        if table_look is not None:
            for attribute in (
                "w:firstRow",
                "w:lastRow",
                "w:firstColumn",
                "w:lastColumn",
                "w:noHBand",
                "w:noVBand",
            ):
                table_look.attrib.pop(qn(attribute), None)
            table_look.set(qn("w:val"), "04A0")
        rows_pr = table.rows[0]._tr.get_or_add_trPr()
        header_marker = OxmlElement("w:tblHeader")
        rows_pr.append(header_marker)

    def _column_widths(self, weights: list[float]) -> list[float]:
        available = self._content_width_inches
        minimum = min(0.55, available / len(weights))
        widths: dict[int, float] = {}
        remaining = available
        active = list(range(len(weights)))
        while active:
            weight_sum = sum(weights[index] for index in active)
            fixed_any = False
            for index in list(active):
                if remaining * weights[index] / weight_sum < minimum:
                    widths[index] = minimum
                    remaining -= minimum
                    active.remove(index)
                    fixed_any = True
            if not fixed_any:
                for index in active:
                    widths[index] = (
                        remaining * weights[index] / weight_sum
                    )
                break
        return [widths[index] for index in range(len(weights))]

    def _render_inline(
        self,
        paragraph,
        children,
        initial_format: dict[str, bool] | None = None,
        task_prefix: bool = False,
    ) -> None:
        formatting = dict(initial_format or {})
        hyperlink = None
        expecting_task_prefix = task_prefix
        for child in children:
            token_type = child.type
            if token_type in ("math_inline", "math_inline_double"):
                self._append_math(
                    paragraph,
                    child.content,
                    display=False,
                    markup=child.markup or "$",
                )
            elif token_type == "text":
                text = child.content
                if expecting_task_prefix:
                    match = _TASK_PREFIX.match(text)
                    if match:
                        marker = "☒" if match.group(1).lower() == "x" else "☐"
                        text = marker + " " + text[match.end():]
                    expecting_task_prefix = False
                self._append_text(paragraph, hyperlink, text, formatting)
            elif token_type == "code_inline":
                self._append_run(
                    paragraph,
                    hyperlink,
                    child.content,
                    {**formatting, "code": True},
                )
            elif token_type == "softbreak":
                self._append_run(paragraph, hyperlink, " ", formatting)
            elif token_type == "hardbreak":
                self._append_run(paragraph, hyperlink, "\n", formatting)
            elif token_type == "strong_open":
                formatting["bold"] = True
            elif token_type == "strong_close":
                formatting.pop("bold", None)
            elif token_type == "em_open":
                formatting["italic"] = True
            elif token_type == "em_close":
                formatting.pop("italic", None)
            elif token_type == "s_open":
                formatting["strike"] = True
            elif token_type == "s_close":
                formatting.pop("strike", None)
            elif token_type == "link_open":
                href = str(child.attrGet("href") or "")
                hyperlink = self._make_hyperlink(paragraph, href)
            elif token_type == "link_close":
                hyperlink = None
            elif token_type == "image":
                self._insert_image(paragraph, child, formatting)
            elif token_type == "html_inline":
                markup = child.content.strip().lower()
                if markup in ("<br>", "<br/>", "<br />"):
                    self._append_run(paragraph, hyperlink, "\n", formatting)
                elif markup:
                    self.warn("行内 HTML 暂不支持，已保留其文字内容。")
                    self._append_run(
                        paragraph, hyperlink, child.content, formatting
                    )

    def _append_math(
        self,
        paragraph,
        latex: str,
        *,
        display: bool,
        markup: str,
    ) -> None:
        try:
            paragraph._p.append(_omml_element(latex, display))
        except Exception:
            self.warn(
                "部分公式无法转换为 Word 原生公式，已保留 LaTeX 原始文本。"
            )
            self._append_run(
                paragraph,
                None,
                markup + latex + markup,
                {},
            )

    def _make_hyperlink(self, paragraph, href: str):
        link = OxmlElement("w:hyperlink")
        if href.startswith("#"):
            link.set(qn("w:anchor"), href[1:])
        elif href:
            relationship_id = paragraph.part.relate_to(
                href,
                "http://schemas.openxmlformats.org/officeDocument/2006/relationships/hyperlink",
                is_external=True,
            )
            link.set(qn("r:id"), relationship_id)
        paragraph._p.append(link)
        return link

    @staticmethod
    def _append_text(paragraph, hyperlink, text: str, formatting) -> None:
        position = 0
        for match in _HIGHLIGHT.finditer(text):
            if match.start() > position:
                _DocxRenderer._append_run(
                    paragraph,
                    hyperlink,
                    text[position:match.start()],
                    formatting,
                )
            _DocxRenderer._append_run(
                paragraph,
                hyperlink,
                match.group(1),
                {**formatting, "highlight": True},
            )
            position = match.end()
        if position < len(text):
            _DocxRenderer._append_run(
                paragraph, hyperlink, text[position:], formatting
            )

    @staticmethod
    def _append_run(paragraph, hyperlink, text: str, formatting) -> None:
        if not text:
            return
        if hyperlink is None:
            run = paragraph.add_run(text)
        else:
            run = hyperlink.add_r()
            from docx.text.run import Run

            run = Run(run, paragraph)
            run.text = text
        if formatting.get("bold"):
            run.bold = True
        if formatting.get("italic"):
            run.italic = True
        if formatting.get("strike"):
            run.font.strike = True
        if formatting.get("code"):
            run.font.name = "Consolas"
            _set_east_asia_font(run, "Microsoft YaHei")
            run.font.size = Pt(9.5)
            _shade(run._r.get_or_add_rPr(), "EEF1F4")
        if formatting.get("highlight"):
            _shade(run._r.get_or_add_rPr(), "FFF2A8")
        if hyperlink is not None:
            run.font.color.rgb = RGBColor(0x18, 0x5A, 0xAA)
            run.font.underline = True

    def _bounded_image_width(
        self,
        pixel_width: int,
        pixel_height: int,
        dpi_x: float,
        dpi_y: float,
        width_limit: float | None = None,
    ) -> float:
        natural_width = pixel_width / dpi_x
        target_width = min(
            natural_width,
            self._content_width_inches,
            width_limit or self._content_width_inches,
        )
        if pixel_width <= 0:
            return 0.25
        physical_height = (
            target_width
            * (pixel_height / dpi_y)
            / (pixel_width / dpi_x)
        )
        if physical_height > self._content_height_inches:
            target_width *= self._content_height_inches / physical_height
        return max(target_width, 0.25)

    def _insert_image(self, paragraph, token, formatting) -> None:
        source = str(token.attrGet("src") or "")
        alt = token.content or "图片"
        title = str(token.attrGet("title") or "")
        caption = title.split("|", 1)[0].strip() if title else ""
        width_limit = None
        if title:
            match = _WIDTH_IN_TITLE.search(" " + title + " ")
            if match:
                width_limit = int(match.group(1)) / 96

        image = None
        should_close = False
        try:
            image, should_close = self._load_image(source)
            if image is None:
                self.warn(
                    f"图片“{alt}”无法嵌入，已在文档中保留替代文字。"
                )
                self._append_run(
                    paragraph, None, f"[图片：{alt}]", formatting
                )
                return
            with Image.open(image) as probe:
                pixel_width, pixel_height = probe.size
                dpi = probe.info.get("dpi", (96, 96))
                dpi_x = float(dpi[0]) if dpi and float(dpi[0]) > 1 else 96.0
                dpi_y = (
                    float(dpi[1])
                    if len(dpi) > 1 and float(dpi[1]) > 1
                    else dpi_x
                )
            target_width = self._bounded_image_width(
                pixel_width,
                pixel_height,
                dpi_x,
                dpi_y,
                width_limit,
            )
            run = paragraph.add_run()
            inline_shape = run.add_picture(
                image, width=Mm(target_width * 25.4)
            )
            if alt.strip():
                inline_shape._inline.docPr.set("descr", alt.strip())
            if caption:
                inline_shape._inline.docPr.set("title", caption)
            if caption:
                caption_run = paragraph.add_run(" " + caption)
                caption_run.font.size = Pt(9)
                caption_run.font.italic = True
                caption_run.font.color.rgb = RGBColor(0x65, 0x70, 0x7B)
        except (OSError, ValueError, UnidentifiedImageError) as exception:
            self.warn(
                f"图片“{alt}”无法嵌入（{type(exception).__name__}），"
                "已在文档中保留替代文字。"
            )
            self._append_run(paragraph, None, f"[图片：{alt}]", formatting)
        finally:
            if should_close and hasattr(image, "close"):
                image.close()

    def _load_image(self, source: str):
        if not source:
            return None, False
        if _DATA_IMAGE.match(source):
            payload = source.split(",", 1)[1]
            raw = base64.b64decode(payload, validate=True)
            return self._normalize_image(raw, ".png")
        if source.lower().startswith("data:"):
            self.warn("仅支持 PNG、JPEG、GIF、BMP 和 WebP Data URL 图片。")
            return None, False

        parsed = urlparse(source)
        if parsed.scheme.lower() in _REMOTE_SCHEMES:
            self.warn("远程图片未自动下载；请将图片保存到本地后重新导出。")
            return None, False
        if parsed.scheme.lower() == "file":
            local_path = Path(url2pathname(unquote(parsed.path)))
            if parsed.netloc and parsed.netloc not in ("", "localhost"):
                local_path = Path(
                    "//" + parsed.netloc + unquote(parsed.path)
                )
        else:
            local_path = Path(unquote(source))
            if not local_path.is_absolute():
                local_path = self.base_dir / local_path
        try:
            local_path = local_path.resolve()
        except OSError:
            return None, False
        if not local_path.is_file():
            self.warn(f"找不到图片文件：{local_path}")
            return None, False
        if local_path.suffix.lower() in {
            ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".tif", ".tiff"
        }:
            return str(local_path), False
        return self._normalize_image(local_path.read_bytes(), local_path.suffix)

    def _normalize_image(self, raw_or_path, suffix: str):
        if isinstance(raw_or_path, str):
            with Image.open(raw_or_path) as image:
                converted = image.convert("RGBA" if image.mode == "P" else image.mode)
                buffer = io.BytesIO()
                converted.save(buffer, format="PNG")
                buffer.seek(0)
                return buffer, True
        buffer = io.BytesIO(raw_or_path)
        try:
            with Image.open(buffer) as image:
                image_format = (image.format or "").upper()
            buffer.seek(0)
            if image_format in {"PNG", "JPEG", "GIF", "BMP", "TIFF"}:
                return buffer, True
            buffer.seek(0)
            with Image.open(buffer) as image:
                converted = image.convert("RGBA" if image.mode == "P" else image.mode)
            output = io.BytesIO()
            converted.save(output, format="PNG")
            output.seek(0)
            return output, True
        except Exception:
            buffer.seek(0)
            return buffer, True


def _validate_markdown_features(markdown: str, renderer: _DocxRenderer) -> None:
    if re.search(r"\[\^[^\]]+\]", markdown):
        renderer.warn("脚注暂按普通文本导出，尚未生成 Word 原生脚注。")
    if re.search(r"\[\[[^\]]+\]\]", markdown):
        renderer.warn("内部双链暂按原始文本导出，未转换为 Word 书签。")
    if re.search(r"(?mi)^>\s*\[![A-Z]+\]", markdown):
        renderer.warn("GitHub Alert 暂按普通引用块导出。")


def _resolve_paths(
    markdown: str,
    source_path: str | os.PathLike[str] | None,
    output_path: str | os.PathLike[str],
) -> tuple[Path, Path]:
    if not isinstance(markdown, str):
        raise DocxExportError("Markdown 内容必须是文本。")
    output = Path(output_path).expanduser()
    if not output.is_absolute():
        output = Path.cwd() / output
    output = output.resolve()
    if output.suffix.lower() != ".docx":
        raise DocxExportError("Word 导出目标必须使用 .docx 扩展名。")
    if not output.parent.is_dir():
        raise DocxExportError(f"导出目录不存在：{output.parent}")

    if source_path:
        source = Path(source_path).expanduser()
        if source.suffix:
            source = source.parent
    else:
        source = output.parent
    if not source.is_absolute():
        source = Path.cwd() / source
    return source.resolve(), output


def _decode_mermaid_diagrams(values) -> dict[str, bytes]:
    diagrams: dict[str, bytes] = {}
    if not isinstance(values, list):
        return diagrams
    for value in values:
        if not isinstance(value, dict):
            continue
        source = value.get("source")
        encoded = value.get("pngBase64")
        if not isinstance(source, str) or not isinstance(encoded, str):
            continue
        try:
            png = base64.b64decode(encoded, validate=True)
        except (ValueError, TypeError):
            continue
        key = _diagram_key(source)
        if key and png:
            diagrams[key] = png
    return diagrams


def convert_markdown_to_docx(
    markdown: str,
    output_path: str | os.PathLike[str],
    *,
    source_path: str | os.PathLike[str] | None = None,
    title: str | None = None,
    mermaid_diagrams=None,
) -> list[str]:
    """Convert Markdown text to an atomic DOCX file and return warnings."""

    base_dir, output = _resolve_paths(markdown, source_path, output_path)
    document_title = (title or output.stem or "未命名文档").strip()
    document = Document()
    _prepare_document(document, document_title)

    parser = MarkdownIt(
        "commonmark",
        {"html": True, "typographer": False},
    ).enable(["table", "strikethrough"]).use(dollarmath_plugin)
    parser.validateLink = _validate_markdown_link
    normalized_markdown = _normalize_math_delimiters(markdown)
    mermaid_images = _decode_mermaid_diagrams(mermaid_diagrams)

    with tempfile.TemporaryDirectory(prefix="nebula-docx-") as directory:
        renderer = _DocxRenderer(
            document,
            base_dir,
            Path(directory),
            mermaid_images,
        )
        _validate_markdown_features(normalized_markdown, renderer)
        tokens = parser.parse(normalized_markdown)
        renderer.render(tokens)

        temporary_output = output.parent / (
            f".{output.stem}.{uuid.uuid4().hex}.tmp.docx"
        )
        try:
            document.save(temporary_output)
            if not zipfile.is_zipfile(temporary_output):
                raise DocxExportError("生成的文件不是有效的 DOCX 容器。")
            os.replace(temporary_output, output)
        except PermissionError as exception:
            raise DocxExportError(
                f"无法写入“{output}”，文件可能正被 Word 占用。"
            ) from exception
        finally:
            try:
                temporary_output.unlink()
            except FileNotFoundError:
                pass

    return renderer.warnings


def _validate_markdown_link(url: str) -> bool:
    """Allow editor-generated file links while rejecting active protocols."""

    lowered = url.strip().lower()
    if lowered.startswith("data:image/"):
        return True
    scheme = urlparse(lowered).scheme
    # Windows drive letters are parsed as one-character schemes by urlparse.
    if not scheme or len(scheme) == 1:
        return True
    return scheme in {"http", "https", "mailto", "file"}
