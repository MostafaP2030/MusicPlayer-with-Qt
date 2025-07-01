#ifndef PANEL_USER_H
#define PANEL_USER_H

#include <QMap>
#include <QLabel>
#include <QWidget>
#include "user.h"
#include "info.h"
#include "home.h" //***

namespace Ui {
class Panel_User;
}

class Panel_User : public QWidget
{
    Q_OBJECT

public:
    explicit Panel_User(QWidget *parent = nullptr);
    ~Panel_User();
    void set_curuser(User& _user);
private slots:
    void on_exit_clicked();

    void on_musicPlayer_clicked();

    void on_userInfo_clicked();

protected:
    void paintEvent(QPaintEvent *event) override;

    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Ui::Panel_User *ui;
    User currentUser;
    QMap<QWidget*, QLabel*> hoverLabelMap;
};

#endif // PANEL_USER_H
