#include <QCoreApplication>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <QDir>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (argc < 3)
        return 1;
    QSvgRenderer renderer(QString::fromUtf8(argv[1]));
    if (!renderer.isValid())
        return 2;
    const QDir out(QString::fromUtf8(argv[2]));
    const QList<int> sizes = {16, 24, 32, 48, 64, 128, 256, 512};
    for (int s : sizes) {
        QImage img(s, s, QImage::Format_ARGB32);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&p);
        p.end();
        img.save(out.filePath(QStringLiteral("icon_%1.png").arg(s)));
    }
    return 0;
}