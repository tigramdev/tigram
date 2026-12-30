"""Pure-Python exteraGram markdown_utils compatibility module."""

import re
from dataclasses import dataclass
from enum import Enum
from typing import List, Optional, Tuple


class TLEntityType(Enum):
    CODE = "code"
    PRE = "pre"
    STRIKETHROUGH = "strikethrough"
    TEXT_LINK = "text_link"
    BOLD = "bold"
    ITALIC = "italic"
    UNDERLINE = "underline"
    SPOILER = "spoiler"
    CUSTOM_EMOJI = "custom_emoji"


@dataclass
class RawEntity:
    type: TLEntityType
    offset: int
    length: int
    language: Optional[str] = None
    url: Optional[str] = None
    document_id: Optional[int] = None


@dataclass
class ParsedMessage:
    text: str
    entities: Tuple[RawEntity, ...]


def to_utf16_len(s: str) -> int:
    return len(s.encode("utf-16-le")) // 2


_TOKEN_RE = re.compile(
    r"(\*\*(.+?)\*\*|__(.+?)__|~~(.+?)~~|\|\|(.+?)\|\||`([^`]+)`|\[([^\]]+)\]\(([^)]+)\))",
    re.S,
)


def parse_markdown(markdown: str) -> ParsedMessage:
    text = markdown.replace("\r\n", "\n")
    out: List[str] = []
    entities: List[RawEntity] = []
    pos = 0
    utf16_pos = 0
    for m in _TOKEN_RE.finditer(text):
        plain = text[pos : m.start()]
        out.append(plain)
        utf16_pos += to_utf16_len(plain)
        if m.group(2) is not None:
            inner, etype, url = m.group(2), TLEntityType.BOLD, None
        elif m.group(3) is not None:
            inner, etype, url = m.group(3), TLEntityType.ITALIC, None
        elif m.group(4) is not None:
            inner, etype, url = m.group(4), TLEntityType.STRIKETHROUGH, None
        elif m.group(5) is not None:
            inner, etype, url = m.group(5), TLEntityType.SPOILER, None
        elif m.group(6) is not None:
            inner, etype, url = m.group(6), TLEntityType.CODE, None
        else:
            inner, etype, url = m.group(7), TLEntityType.TEXT_LINK, m.group(8)
        ln = to_utf16_len(inner)
        entities.append(RawEntity(type=etype, offset=utf16_pos, length=ln, url=url))
        out.append(inner)
        utf16_pos += ln
        pos = m.end()
    tail = text[pos:]
    out.append(tail)
    return ParsedMessage(text="".join(out), entities=tuple(entities))


__all__ = ["parse_markdown", "TLEntityType", "RawEntity", "ParsedMessage", "to_utf16_len"]
