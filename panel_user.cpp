#include "panel_user.h"
#include "ui_panel_user.h"
#include <QGraphicsDropShadowEffect>


Panel_User::Panel_User(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::Panel_User)
    ,currentUser(nullptr)
{
    ui->setupUi(this);

    // فرضاً ویجت‌ها: exit, musicPlayer, userInfo
    hoverLabelMap.insert(ui->exit, ui->labelExit);
    hoverLabelMap.insert(ui->musicPlayer, ui->labelMusic);
    hoverLabelMap.insert(ui->userInfo, ui->labelUser);

    // نصب eventFilter روی هر ویجت
    for (auto w : hoverLabelMap.keys()) {
        w->installEventFilter(this);
    }


}

bool Panel_User::eventFilter(QObject *watched, QEvent *event)
{
    if (QWidget* widget = qobject_cast<QWidget*>(watched)) {
        if (hoverLabelMap.contains(widget)) {
            QLabel* relatedLabel = hoverLabelMap.value(widget);

            if (event->type() == QEvent::Enter) {
                relatedLabel->setStyleSheet("color: #ff00ff;");
            }
            else if (event->type() == QEvent::Leave) {
                relatedLabel->setStyleSheet("color: #00faff;");
            }
        }
    }

    return false;  // چون رویداد رو فقط بررسی کردیم، نه مصرفش}
}

Panel_User::~Panel_User()
{
    delete ui;
}

void Panel_User::set_curuser(User& _user)
{
    currentUser.set_user_name(_user.get_user_name());
    currentUser.set_name(_user.get_name());
    currentUser.set_password(_user.get_password());
    currentUser.set_email(_user.get_email());
}

void Panel_User::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    QPixmap background(":/JukeBox/Icon/forgetPassword.jpg"); // یا مسیر مستقیم مثل "C:/path/to/image.jpg"
    painter.drawPixmap(rect(), background); // تصویر را فیت با ویجت می‌کند
}

void Panel_User::on_exit_clicked()
{
    close();
}

void Panel_User::on_musicPlayer_clicked()
{
    home *pagemusic = home::single();
    QString encryptedUsername = currentUser.get_user_name();
    pagemusic->set_username(encryptedUsername);
    pagemusic->loadUserData(encryptedUsername);
    pagemusic->show();
    this->close();
}

void Panel_User::on_userInfo_clicked()
{
    Info * i = new Info();
    i->set_info(currentUser);
    i->show();
}

