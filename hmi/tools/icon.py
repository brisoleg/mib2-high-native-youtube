"""Draws unit/tile.png (128x128) in the style of the factory's tile icons: thin outline, light to grey."""
import sys
from PySide6.QtCore import QPointF, QRectF, Qt
from PySide6.QtGui import QColor, QImage, QLinearGradient, QBrush, QPainter, QPen, QPolygonF

image = QImage(128, 128, QImage.Format_ARGB32); image.fill(Qt.transparent)
p = QPainter(image); p.setRenderHint(QPainter.Antialiasing)


def draw(brush, dy):
    pen = QPen(brush, 3.5); pen.setJoinStyle(Qt.RoundJoin); p.setPen(pen)
    p.drawRoundedRect(QRectF(16, 32 + dy, 96, 64), 14, 14)
    p.drawPolygon(QPolygonF([QPointF(54, 48 + dy), QPointF(54, 80 + dy), QPointF(82, 64 + dy)]))


draw(QBrush(QColor(0, 0, 0, 150)), 2)
light = QLinearGradient(0, 30, 0, 98); light.setColorAt(0, QColor(245, 245, 245)); light.setColorAt(1, QColor(150, 152, 156))
draw(QBrush(light), 0)
p.end(); image.save(sys.argv[1])
