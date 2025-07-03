#ifndef HOME_H
#define HOME_H

#include "ui_home.h"
#include "style_playlistitem.h"
#include "serverdialog.h"
#include <QMainWindow>
#include <QString>
#include <QDir>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QMediaMetaData>
#include <QListWidget>
#include <QFileDialog>
#include <QAudioOutput>
#include <QPixmap>
#include <QImage>
#include <QScreen>
#include <QMenu>
#include <QTimer>
#include <QPen>
#include <QColor>
#include <QMouseEvent>
#include "new_playlist.h"
#include "new_queue.h"
#include "musicnetwork.h"   // اضافه برای شبکه

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QMessageBox>
#include <QStandardPaths>

// #include <taglib/fileref.h>
// #include <taglib/tag.h>
// #include <taglib/mpeg/mpegfile.h> // برای دسترسی به TagLib::MPEG::File
// #include <taglib/mpeg/id3v2/id3v2tag.h> // برای دسترسی به TagLib::ID3v2::Tag
// #include <taglib/mpeg/id3v2/frames/attachedpictureframe.h> // برای دسترسی به AttachedPictureFrame
// #include <taglib/toolkit/tbytevector.h> // برای TagLib::ByteVector

#include <QNetworkInterface>

#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRadialGradient>
#include <QTimer>
#include <QVector>
#include <QRandomGenerator>
#include <QPixmap>
#include <QtMath>
#include <QDebug>
#include <QScrollBar>

enum state{
    disable = 1,
    once,
    list
};
enum pic{
    cover = 1,
    v1,
    v2,
    v3
};

QT_BEGIN_NAMESPACE
namespace Ui {
class home;
}
QT_END_NAMESPACE

class home : public QMainWindow
{
    Q_OBJECT

public:
    ~home();
    void playMusic(const QString &filePath);
    static home* single();

    void add_to_playlist(int tabIndex, const QStringList& itemText);
    void add_to_queue(int tabIndex, const QStringList& itemTextList);
    void set_username(QString un);
    void saveUserData(const QString& username);
    void loadUserData(const QString& username);
    void sendCurrentPlaylist();
    void delete_music_everywhere();
protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
    void on_moje_clicked();
    void onPositionChanged(qint64 position);
    void onDurationChanged(qint64 duration);
    void on_addMusic_clicked();
    void on_pushButton_4_clicked();
    void on_tableMusic_doubleClicked(const QModelIndex &index);
    void stopMusic();
    void pauseMusic();
    void on_valume_clicked();
    void showContextMenu(const QPoint &pos);
    void on_new_playlist_clicked();
    void creat_list(const QString &name);
    void on_pushButton_8_clicked();
    void on_pushButton_5_clicked();
    void on_pushButton_9_clicked();
    void play_list_play(QListWidgetItem* item);
    void on_pushButton_7_clicked();
    void on_pushButton_clicked();
    void creat_queue(const QString &name);
    void play_queue(QListWidgetItem *item);
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void on_pushButton_6_clicked();

    // --- بخش شبکه (MusicNetwork) ---
    //void onHostRoomClicked();   // مثلاً متصل به دکمه "ایجاد اتاق"
    //void onJoinRoomClicked();   // مثلاً متصل به دکمه "پیوستن به اتاق"
    void handlePlayPauseFromNetwork(const QString& songTitle, const QString& action, qint64 pos);

    void on_pushButton_2_clicked();

    void on_pushButton_3_clicked();

    void sendNetworkPlaybackState();

    void sendFileToNetwork(const QString& songTitle, QTcpSocket* socket);
    void addReceivedFileToTable(const QString& songTitle, const QString& fileName, const QByteArray& fileData);
    void onSourceChanged(const QUrl &media); // اسلات جدید با پارامتر QUrl

private:
    home(QWidget *parent = nullptr);
    static home* address;
    QListWidget* listWidget = nullptr;
    int tabindex = -1;
    QWidget* tabWidget = nullptr;
    Ui::home *ui;
    QMediaPlayer *player;
    QAudioOutput *audioOutput;
    int repeat = disable;
    bool is_list = false;
    bool is_shuffle = false;
    bool is_queue = false;
    void extractMetadata(const QString &filePath, int row);
    void set_progressbar(int parts);
    void tab_text(QString name);
    void set_cover();
    void set_info();
    void updatePlayButtonIcon();

    QString username = "";
    QTimer *visualizerTimer = nullptr;
    void updateVisualizer();
    int visualizerBarCount = 30;
    int visualizerMaxHeight = 185;
    QColor currentVisualizerColor;
    pic status = cover;
    // bool waveModel = false;

    // --- عضو شبکه ---
    MusicNetwork* musicNetwork = nullptr;
    bool isRemoteChange = false;
    void updateNetworkStatus(const QString& status);
    QImage extractCoverArtFromMp3(const QString &filePath);
    QString getLocalIPv4Address();

    QPixmap currentSingerImage;
    // ویژوالایزرها
    void drawVisualizerV1(QPainter& painter, const QSize& size);
    void drawVisualizerV2(QPainter& painter, const QSize& size);
    void drawVisualizerV3(QPainter& painter, const QSize& size);
    void drawStaticVisualizerV1(QPainter& painter, const QSize& size);
    void drawStaticVisualizerV2(QPainter& painter, const QSize& size);
    void drawStaticVisualizerV3(QPainter& painter, const QSize& size);
    void on_list_item_right_click(const QPoint &pos);
    void on_playlist_tab_right_click(const QPoint &pos);
    void on_queue_tab_right_click(const QPoint &pos);
    void stripCoverFromMp3(const QString &filePath);
};

#endif // HOME_H
