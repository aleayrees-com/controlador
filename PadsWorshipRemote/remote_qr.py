"""Adapt the QR encoder to compact rows for the VST display."""

from __future__ import annotations

import qrcode


def qr_rows(url: str) -> list[str]:
    """Encode a phone invitation with quiet border; e.g. qr_rows('https://example.com')."""
    code = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M,
        border=4, box_size=1)
    code.add_data(url)
    code.make(fit=True)
    return ["".join("1" if cell else "0" for cell in row)
        for row in code.get_matrix()]
