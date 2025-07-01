#ifndef INFO_H
#define INFO_H

#include <QWidget>
#include "user.h"

#include <QPainter> // Add this include for QPainter
#include <QPaintEvent> // Add this include for QPaintEvent
#include <QPixmap> // Add this include for QPixmap
#include <QResizeEvent>

#include <QFile>

namespace Ui {
class Info;
}

class Info : public QWidget
{
    Q_OBJECT

public:
    explicit Info(QWidget *parent = nullptr);
    ~Info();
    void set_info(User& u);

protected:
    void paintEvent(QPaintEvent *) override;

private slots:

    void on_OK_clicked();

    void on_return_2_clicked();

    void on_edit_clicked();

    void on_Username_returnPressed();

    void on_Name_returnPressed();

    void on_Email_returnPressed();

private:
    Ui::Info *ui;
    QString twoWayDecrypt(const QString &input);
    QString Username;
    bool Update_User();
    bool isUsernameTaken(const QString &username);
    QString twoWayEncrypt(const QString &input);
    User* user;
    bool updateUsernameInsideJsonFile(const QString &username, const QString &newUsername);
};

#endif // INFO_H
